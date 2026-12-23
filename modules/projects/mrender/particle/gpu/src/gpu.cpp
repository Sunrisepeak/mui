module mrender.particle.gpu;

import std;
import mlibs.math;

namespace mrender::particle::gpu {

namespace rhi = mlibs::rhi;
namespace math = mlibs::math;
using math::Mat4;

namespace {

// A particle as its batch holds it, read by the device where it is.
static_assert(std::is_trivially_copyable_v<Particle> && std::is_standard_layout_v<Particle> && sizeof(Particle) == 40);
constexpr std::array<rhi::VertexAttribute, 4> attributes{rhi::VertexAttribute{0, rhi::VertexFormat::float3, 0}, rhi::VertexAttribute{1, rhi::VertexFormat::float1, 12},
                                                         rhi::VertexAttribute{2, rhi::VertexFormat::float4, 16}, rhi::VertexAttribute{3, rhi::VertexFormat::float1, 32}};
constexpr std::uint32_t corners = 6;  // of a particle's square
struct Row {
    float x = 0, y = 0, z = 0, w = 0;
};
Row row_of(const Mat4& matrix, int row) noexcept {
    return {matrix.at(0, static_cast<std::size_t>(row)), matrix.at(1, static_cast<std::size_t>(row)), matrix.at(2, static_cast<std::size_t>(row)), matrix.at(3, static_cast<std::size_t>(row))};
}

}  // namespace

rhi::ShaderFormats Pass::shader_formats() noexcept { return shaders::particle::particle_vs.formats(); }

rhi::Result<Pass> Pass::make(rhi::Device& device) {
    const std::array<rhi::VertexBufferLayout, 1> layout{rhi::VertexBufferLayout{sizeof(Particle), true, attributes}};
    const auto made = [&](rhi::Blend blend, const char* label) {
        return device.create(rhi::GraphicsPipelineDesc{.vertex = &shaders::particle::particle_vs,
                                                       .fragment = &shaders::particle::particle_fs,
                                                       .vertex_buffers = layout,
                                                       .target = rhi::Format::rgba16_float,
                                                       .blend = blend,
                                                       .label = label});
    };
    auto added = made(rhi::Blend::additive(), "mrender.particle.added");
    if (!added) return std::unexpected(added.error());
    auto laid = made(rhi::Blend::premultiplied(), "mrender.particle.laid");
    if (!laid) {
        device.destroy(*added);
        return std::unexpected(laid.error());
    }
    auto nearest = device.create(rhi::SamplerDesc{rhi::Filter::nearest, rhi::Filter::nearest});
    if (!nearest) {
        device.destroy(*added), device.destroy(*laid);
        return std::unexpected(nearest.error());
    }
    Pass pass;
    pass.device_ = &device, pass.added_ = *added, pass.laid_ = *laid, pass.nearest_ = *nearest;
    return pass;
}

Pass::Pass(Pass&& other) noexcept = default;
Pass& Pass::operator=(Pass&& other) noexcept {
    if (this != &other) {
        std::destroy_at(this);
        std::construct_at(this, std::move(other));
    }
    return *this;
}
Pass::~Pass() { release(); }
void Pass::release() noexcept {
    if (!device_) return;
    static_cast<void>(device_->wait_idle());
    if (added_) device_->destroy(added_);
    if (laid_) device_->destroy(laid_);
    if (nearest_) device_->destroy(nearest_);
    if (particles_) device_->destroy(particles_);
    for (const auto& [picture, sprite] : sprites_) device_->destroy(sprite.texture), device_->destroy(sprite.sampler);
    sprites_.clear();
    device_ = nullptr;
}

void Pass::forget(const mesh::Texture* sprite) noexcept {
    const auto found = sprites_.find(sprite);
    if (found == sprites_.end() || !device_) return;
    static_cast<void>(device_->wait_idle());
    device_->destroy(found->second.texture), device_->destroy(found->second.sampler);
    sprites_.erase(found);
}

// The reference's order: every particle in front of the eye, the farthest first; at one distance, in the batches' order and
// each batch's (what a stable sort gives, with no buffer of its own).
void Pass::order(std::span<const Batch> batches, const scene::View& view) {
    placed_.clear(), ordered_.clear(), runs_.clear();  // kept: a steady frame allocates nothing
    for (std::uint32_t batch = 0; batch < batches.size(); ++batch)
        for (std::uint32_t index = 0; index < batches[batch].particles.size(); ++index) {
            const Particle& one = batches[batch].particles[index];
            const float distance = -(view.view * math::Vec4{one.at, 1}).z;
            if (distance > 0 && one.size > 0) placed_.push_back({distance, batch, index});
        }
    std::ranges::sort(placed_, [](const Placed& one, const Placed& other) {
        if (one.distance != other.distance) return one.distance > other.distance;
        return one.batch != other.batch ? one.batch < other.batch : one.index < other.index;
    });
    for (const Placed& one : placed_) {
        if (runs_.empty() || runs_.back().batch != one.batch) runs_.push_back({one.batch, static_cast<std::uint32_t>(ordered_.size()), 0});
        ordered_.push_back(batches[one.batch].particles[one.index]);
        ++runs_.back().count;
    }
}

rhi::Result<void> Pass::record(rhi::CommandList& list, std::span<const Batch> batches, const scene::View& view, rhi::Texture light, rhi::Texture surface, std::uint32_t width,
                               std::uint32_t height) {
    last_ = {};
    runs_.clear(), wholes_.clear();
    std::uint32_t all = 0;
    bool in_order = false;  // light added is the same in any order: only what hides what is behind it asks for one
    for (std::uint32_t batch = 0; batch < batches.size(); ++batch) {
        const auto count = static_cast<std::uint32_t>(batches[batch].particles.size());
        wholes_.push_back(particle::whole_of(batches[batch]));
        in_order |= batches[batch].blend == Blend::over && count > 0;
        if (count) runs_.push_back({batch, all, count});
        all += count, last_.pictured += batches[batch].sprite ? count : 0;
    }
    last_.particles = all;
    if (!all) return {};
    if (all > room_) {
        if (particles_) {
            static_cast<void>(device_->wait_idle());
            device_->destroy(particles_);
            particles_ = {}, room_ = 0;
        }
        const std::uint32_t room = std::bit_ceil(all);
        auto buffer = device_->create(rhi::BufferDesc{static_cast<std::uint32_t>(room * sizeof(Particle)), rhi::BufferUsage::vertex, "mrender.particle.particles"});
        if (!buffer) return std::unexpected(buffer.error());
        particles_ = *buffer, room_ = room;
    }
    if (in_order) {
        order(batches, view);
        if (runs_.empty()) return {};  // all of them behind the eye
        list.upload(particles_, 0, std::span<const Particle>(ordered_));
    } else {
        for (const Run& run : runs_) list.upload(particles_, static_cast<std::uint32_t>(run.first * sizeof(Particle)), batches[run.batch].particles);
    }
    last_.runs = static_cast<std::uint32_t>(runs_.size());
    // Each picture a run reads, on the device the first time it is seen.
    for (const Run& run : runs_) {
        const mesh::Texture* picture = batches[run.batch].sprite;
        if (!picture || sprites_.contains(picture)) continue;
        auto texture = mesh::gpu::picture_on(*device_, list, *picture, "mrender.particle.sprite");
        if (!texture) return std::unexpected(texture.error());
        auto sampler = device_->create(mesh::gpu::sampler_of(*picture));
        if (!sampler) {
            device_->destroy(*texture);
            return std::unexpected(sampler.error());
        }
        sprites_.emplace(picture, Sprite{*texture, *sampler});
        ++last_.uploaded;
    }
    struct SeenUniforms {
        Row view[4], projection[4], frame, shape;
    } seen{};
    for (int row = 0; row < 4; ++row) seen.view[row] = row_of(view.view, row), seen.projection[row] = row_of(view.projection, row);
    const float pixels_a_unit = std::abs(view.projection.at(1, 1)) * static_cast<float>(height) * 0.5f;  // at a distance of 1
    seen.frame = {static_cast<float>(width), static_cast<float>(height), pixels_a_unit, 0};
    list.begin_render({light, rhi::LoadOp::load});
    list.set_viewport(0, 0, static_cast<float>(width), static_cast<float>(height));
    for (const Run& run : runs_) {
        const Batch& batch = batches[run.batch];
        const bool over = batch.blend == Blend::over;
        const Sprite* sprite = batch.sprite ? &sprites_.at(batch.sprite) : nullptr;
        seen.shape = {wholes_[run.batch].cover, sprite ? static_cast<float>(batch.sprite->width) : 0.0f, particle::spot_from, particle::spot_whole};
        list.set_pipeline(over ? laid_ : added_);
        list.push_uniforms(rhi::Stage::vertex, 0, seen);
        const float sizes = batch.sprite ? static_cast<float>(std::min(static_cast<std::uint32_t>(batch.sprite->sizes.size()),
                                                                        rhi::levels_of(static_cast<std::uint32_t>(batch.sprite->width), static_cast<std::uint32_t>(batch.sprite->height))))
                                         : 0.0f;
        const mesh::Texture::Seen& whole = wholes_[run.batch];
        const struct {
            Row frame, picture, whole;
        } told{{static_cast<float>(width), static_cast<float>(height), batch.soft, over ? 1.0f : 0.0f}, {sprite ? 1.0f : 0.0f, sizes, 0, 0}, {whole.light.x, whole.light.y, whole.light.z, 0}};
        list.push_uniforms(rhi::Stage::fragment, 0, told);
        list.bind_texture(rhi::Stage::fragment, 0, surface, nearest_);
        // A run with no picture reads none: the surface stands in the slot.
        list.bind_texture(rhi::Stage::fragment, 1, sprite ? sprite->texture : surface, sprite ? sprite->sampler : nearest_);
        list.bind_vertex_buffer(0, particles_, static_cast<std::uint32_t>(run.first * sizeof(Particle)));
        list.draw(corners, run.count);
    }
    list.end_render();
    return {};
}

}  // namespace mrender::particle::gpu
