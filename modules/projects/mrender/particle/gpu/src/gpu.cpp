module mrender.particle.gpu;

import std;
import mlibs.math;

namespace mrender::particle::gpu {

namespace rhi = mlibs::rhi;
namespace math = mlibs::math;
using math::Mat4;

struct Pass::Corner {
    float eye[3];
    float square[2];
    float colour[4];
    float footprint;
    float grain[4];  // where it is laid on the picture, the laid square's half side, how much a pixel it covers takes
    float spot;      // how much of it is its shape looked at by the pixels' middles
};

namespace {

constexpr std::array<rhi::VertexAttribute, 6> attributes{rhi::VertexAttribute{0, rhi::VertexFormat::float3, 0}, rhi::VertexAttribute{1, rhi::VertexFormat::float2, 12},
                                                         rhi::VertexAttribute{2, rhi::VertexFormat::float4, 20}, rhi::VertexAttribute{3, rhi::VertexFormat::float1, 36},
                                                         rhi::VertexAttribute{4, rhi::VertexFormat::float4, 40}, rhi::VertexAttribute{5, rhi::VertexFormat::float1, 56}};
struct Row {
    float x = 0, y = 0, z = 0, w = 0;
};
Row row_of(const Mat4& matrix, int row) noexcept {
    return {matrix.at(0, static_cast<std::size_t>(row)), matrix.at(1, static_cast<std::size_t>(row)), matrix.at(2, static_cast<std::size_t>(row)), matrix.at(3, static_cast<std::size_t>(row))};
}

}  // namespace

rhi::ShaderFormats Pass::shader_formats() noexcept { return shaders::particle::particle_vs.formats(); }

rhi::Result<Pass> Pass::make(rhi::Device& device) {
    const std::array<rhi::VertexBufferLayout, 1> layout{rhi::VertexBufferLayout{sizeof(Corner), false, attributes}};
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
    if (corners_) device_->destroy(corners_);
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

rhi::Result<void> Pass::record(rhi::CommandList& list, std::span<const Batch> batches, const scene::View& view, rhi::Texture light, rhi::Texture surface, std::uint32_t width,
                               std::uint32_t height) {
    last_ = {};
    // The reference's order: every particle in front of the eye, the farthest first; at one distance, in the
    // batches' order.
    std::vector<Placed>& placed = placed_;  // kept: a steady frame allocates nothing
    placed.clear();
    for (std::uint32_t batch = 0; batch < batches.size(); ++batch)
        for (std::uint32_t index = 0; index < batches[batch].particles.size(); ++index) {
            ++last_.particles;
            const Particle& one = batches[batch].particles[index];
            const math::Vec4 middle = view.view * math::Vec4{one.at, 1};
            if (!(middle.z < 0) || !(one.size > 0)) {
                ++last_.outside;
                continue;
            }
            if (batches[batch].sprite) ++last_.pictured;
            placed.push_back({{middle.x, middle.y, middle.z}, -middle.z, batch, index});
        }
    // At one distance, the batches' order and each batch's: what a stable sort gives, with no buffer of its own.
    std::ranges::sort(placed, [](const Placed& one, const Placed& other) {
        if (one.distance != other.distance) return one.distance > other.distance;
        return one.batch != other.batch ? one.batch < other.batch : one.index < other.index;
    });
    laid_out_.clear(), runs_.clear();
    wholes_.clear();
    for (const Batch& batch : batches) wholes_.push_back(particle::whole_of(batch));
    const float pixels_a_unit = std::abs(view.projection.at(1, 1)) * static_cast<float>(height) * 0.5f;  // at a distance of 1
    for (const Placed& one : placed) {
        const Batch& batch = batches[one.batch];
        const Particle& particle = batch.particles[one.index];
        const float half = particle.size * 0.5f, cos_turn = math::det::cos(particle.turn), sin_turn = math::det::sin(particle.turn);
        // The reference's: texels of the picture a pixel covers, its width over the particle's width in pixels.
        const float across_pixels = 2 * half * pixels_a_unit / one.distance;
        const float footprint = batch.sprite && across_pixels > 0 ? static_cast<float>(batch.sprite->width) / across_pixels : 1;
        const Grain grain = particle::grain_of(one.middle, half, wholes_[one.batch].cover, view.projection, static_cast<int>(width), static_cast<int>(height));
        // Its square in the eye's space, turned; laid by area, a square upright on the picture that holds every pixel it
        // covers any of (and the turned square's, while some of its shape is looked at).
        const bool laid = grain.spot < 1 && grain.radius > 0;
        const float wide = laid ? std::max(grain.spot > 0 ? grain.radius * 1.4143f : 0.0f, grain.half + 0.51f) * (half / grain.radius) : 0.0f;
        const auto corner = [&](float across, float up) {
            const float right = laid ? across * wide : (across * cos_turn - up * sin_turn) * half, above = laid ? up * wide : (across * sin_turn + up * cos_turn) * half;
            // Its place on the particle's own square.
            const float u = laid ? (right * cos_turn + above * sin_turn) / half : across, v = laid ? (above * cos_turn - right * sin_turn) / half : up;
            return Corner{{one.middle.x + right, one.middle.y + above, one.middle.z}, {u, v}, {particle.colour.x, particle.colour.y, particle.colour.z, particle.colour.w}, footprint,
                          {grain.x, grain.y, grain.half, grain.cover}, grain.spot};
        };
        const Corner low_left = corner(-1, -1), low_right = corner(1, -1), high_right = corner(1, 1), high_left = corner(-1, 1);
        if (runs_.empty() || runs_.back().batch != one.batch) runs_.push_back({one.batch, static_cast<std::uint32_t>(laid_out_.size()), 0});
        for (const Corner& made : {low_left, low_right, high_right, low_left, high_right, high_left}) laid_out_.push_back(made);
        runs_.back().count += 6;
    }
    last_.runs = static_cast<std::uint32_t>(runs_.size());
    if (laid_out_.empty()) return {};
    if (laid_out_.size() > room_) {
        if (corners_) {
            static_cast<void>(device_->wait_idle());
            device_->destroy(corners_);
            corners_ = {};
        }
        const auto room = static_cast<std::uint32_t>(std::bit_ceil(laid_out_.size()));
        auto buffer = device_->create(rhi::BufferDesc{static_cast<std::uint32_t>(room * sizeof(Corner)), rhi::BufferUsage::vertex, "mrender.particle.corners"});
        if (!buffer) return std::unexpected(buffer.error());
        corners_ = *buffer, room_ = room;
    }
    list.upload(corners_, 0, std::span<const Corner>(laid_out_));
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
    struct ViewUniforms {
        Row projection[4];
    } seen{};
    for (int row = 0; row < 4; ++row) seen.projection[row] = row_of(view.projection, row);
    list.begin_render({light, rhi::LoadOp::load});
    list.set_viewport(0, 0, static_cast<float>(width), static_cast<float>(height));
    for (const Run& run : runs_) {
        const Batch& batch = batches[run.batch];
        const bool over = batch.blend == Blend::over;
        list.set_pipeline(over ? laid_ : added_);
        list.push_uniforms(rhi::Stage::vertex, 0, seen);
        const Sprite* sprite = batch.sprite ? &sprites_.at(batch.sprite) : nullptr;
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
        list.bind_vertex_buffer(0, corners_);
        list.draw(run.count, 1, run.first);
    }
    list.end_render();
    return {};
}

}  // namespace mrender::particle::gpu
