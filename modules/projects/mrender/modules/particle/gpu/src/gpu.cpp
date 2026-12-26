module mrender.particle.gpu;

import std;
import mlibs.math;

namespace mrender::particle::gpu {

namespace rhi = mlibs::rhi;
namespace math = mlibs::math;
using math::Mat4;

namespace {

// A particle as its batch holds it, read by the device where it is: in the middle of its stretch, where that begins, where
// it ends — the same one three times where it stands.
static_assert(std::is_trivially_copyable_v<Particle> && std::is_standard_layout_v<Particle> && sizeof(Particle) == 40);
constexpr std::size_t   moments = 3;
constexpr std::uint32_t corners = 6;  // of a particle's square
constexpr std::array<std::array<rhi::VertexAttribute, 4>, moments> attributes = [] {
    std::array<std::array<rhi::VertexAttribute, 4>, moments> made;
    for (std::uint32_t moment = 0; moment < moments; ++moment)
        made[moment] = {rhi::VertexAttribute{moment * 4, rhi::VertexFormat::float3, 0}, rhi::VertexAttribute{moment * 4 + 1, rhi::VertexFormat::float1, 12},
                        rhi::VertexAttribute{moment * 4 + 2, rhi::VertexFormat::float4, 16}, rhi::VertexAttribute{moment * 4 + 3, rhi::VertexFormat::float1, 32}};
    return made;
}();
bool goes(const Batch& batch) noexcept { return batch.first.size() == batch.particles.size() && batch.last.size() == batch.particles.size(); }
struct Row {
    float x = 0, y = 0, z = 0, w = 0;
};
Row row_of(const Mat4& matrix, int row) noexcept {
    return {matrix.at(0, static_cast<std::size_t>(row)), matrix.at(1, static_cast<std::size_t>(row)), matrix.at(2, static_cast<std::size_t>(row)), matrix.at(3, static_cast<std::size_t>(row))};
}

}  // namespace

rhi::ShaderFormats Pass::shader_formats() noexcept { return shaders::particle::particle_vs.formats(); }

rhi::Result<Pass> Pass::make(rhi::Device& device) {
    std::array<rhi::VertexBufferLayout, moments> layout;
    for (std::size_t moment = 0; moment < moments; ++moment) layout[moment] = {sizeof(Particle), true, attributes[moment]};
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
    device_->destroy(found->second.texture), device_->destroy(found->second.sampler);
    sprites_.erase(found);
}

Pass::Kept Pass::kept_of(const Batch& batch) noexcept {
    const bool moving = goes(batch);
    return {batch.particles.data(), moving ? batch.first.data() : nullptr, moving ? batch.last.data() : nullptr, batch.id, batch.version, static_cast<std::uint32_t>(batch.particles.size()), moving};
}

void Pass::submitted() noexcept {
    if (!giving_.empty()) held_.swap(giving_);
    giving_.clear();
    for (const mesh::Texture* picture : picturing_)
        if (const auto found = sprites_.find(picture); found != sprites_.end()) found->second.there = true;
    picturing_.clear();
}

// The reference's order: every particle in front of the eye, the farthest first; at one distance, in the batches' order and
// each batch's (what a stable sort gives, with no buffer of its own). One laid along its way is where it is at the instant.
void Pass::order(std::span<const Batch> batches, const scene::View& view, float at, int width, int height) {
    placed_.clear(), runs_.clear();  // kept: a steady frame allocates nothing
    for (std::uint32_t batch = 0; batch < batches.size(); ++batch) {
        const Batch& of = batches[batch];
        for (std::uint32_t index = 0; index < of.particles.size(); ++index) {
            const Particle one = goes(of) ? at_of(of.first[index], of.particles[index], of.last[index], at,
                                                  put_from(-math::point(view.view, of.particles[index].at).z, view.projection, width, height))
                                          : of.particles[index];
            const float distance = -math::point(view.view, one.at).z;
            if (distance > 0 && one.size > 0) placed_.push_back({distance, batch, index});
        }
    }
    std::ranges::sort(placed_, [](const Placed& one, const Placed& other) {
        if (one.distance != other.distance) return one.distance > other.distance;
        return one.batch != other.batch ? one.batch < other.batch : one.index < other.index;
    });
    const auto count = static_cast<std::uint32_t>(placed_.size());
    ordered_.resize(moments * placed_.size());
    for (std::uint32_t place = 0; place < count; ++place) {
        const Placed& one = placed_[place];
        const Batch& of = batches[one.batch];
        if (runs_.empty() || runs_.back().batch != one.batch) runs_.push_back({one.batch, 0, {place, count + place, 2 * count + place}});
        ordered_[place] = of.particles[one.index];
        ordered_[count + place] = goes(of) ? of.first[one.index] : of.particles[one.index];
        ordered_[2 * count + place] = goes(of) ? of.last[one.index] : of.particles[one.index];
        ++runs_.back().count;
    }
}

// Room for so many particles on the device.
rhi::Result<void> Pass::make_room(std::uint32_t particles) {
    if (particles <= room_) return {};
    held_.clear();
    if (particles_) {
        device_->destroy(particles_);
        particles_ = {}, room_ = 0;
    }
    const std::uint32_t room = std::bit_ceil(particles);
    auto buffer = device_->create(rhi::BufferDesc{static_cast<std::uint32_t>(room * sizeof(Particle)), rhi::BufferUsage::vertex, "mrender.particle.particles"});
    if (!buffer) return std::unexpected(buffer.error());
    particles_ = *buffer, room_ = room;
    return {};
}

rhi::Result<void> Pass::record(rhi::CommandList& list, std::span<const Batch> batches, const scene::View& view, rhi::Texture light, rhi::Texture surface, std::uint32_t width,
                               std::uint32_t height, const std::optional<Moment>& moment) {
    last_ = {};
    // What an earlier list was to give and nothing said was submitted is not there.
    giving_.clear(), picturing_.clear();
    const Moment instant = moment.value_or(Moment{});
    const std::optional<Mat4> inverse = math::inverse(view.projection);
    if (!inverse) return {};
    runs_.clear(), wholes_.clear();
    std::uint32_t taken = 0;
    bool in_order = false, same = held_.size() == batches.size();  // light added is the same in any order: only what hides what is behind it asks for one
    for (std::uint32_t batch = 0; batch < batches.size(); ++batch) {
        const Batch& of = batches[batch];
        const auto count = static_cast<std::uint32_t>(of.particles.size());
        wholes_.push_back(particle::whole_of(of));
        in_order |= of.blend == Blend::over && count > 0;
        same = same && of.version != 0 && held_[batch] == kept_of(of);
        if (count) runs_.push_back(goes(of) ? Run{batch, count, {taken, taken + count, taken + 2 * count}} : Run{batch, count, {taken, taken, taken}});
        taken += goes(of) ? moments * count : count, last_.particles += count, last_.pictured += of.sprite ? count : 0;
    }
    if (in_order) {
        order(batches, view, instant.at, static_cast<int>(width), static_cast<int>(height));
        if (runs_.empty()) return {};  // all of them behind the eye
        if (auto ready = make_room(static_cast<std::uint32_t>(ordered_.size())); !ready) return ready;
        held_.clear();
        list.upload(particles_, 0, std::span<const Particle>(ordered_));
        last_.given = static_cast<std::uint32_t>(placed_.size());
    } else {
        if (runs_.empty()) return {};
        if (auto ready = make_room(taken); !ready) return ready;
        if (!same) {
            for (const Run& run : runs_) {
                const Batch& of = batches[run.batch];
                const auto give = [&](std::span<const Particle> particles, std::uint32_t at) { list.upload(particles_, static_cast<std::uint32_t>(at * sizeof(Particle)), particles); };
                give(of.particles, run.at[0]);
                if (goes(of)) give(of.first, run.at[1]), give(of.last, run.at[2]);
                last_.given += run.count;
            }
            // The buffer is being written over: it holds these once the list is submitted, and till then nothing.
            held_.clear();
            for (const Batch& of : batches) giving_.push_back(kept_of(of));
        }
    }
    last_.runs = static_cast<std::uint32_t>(runs_.size());
    // Each picture a run reads, on the device the first time it is seen.
    for (const Run& run : runs_) {
        const mesh::Texture* picture = batches[run.batch].sprite;
        if (!picture || std::ranges::contains(picturing_, picture)) continue;
        const auto found = sprites_.find(picture);
        if (found != sprites_.end() && found->second.there) continue;
        // Made, or written again: the list it was written on was not said to have reached the device.
        auto texture = mesh::gpu::picture_on(*device_, list, *picture, "mrender.particle.sprite", found != sprites_.end() ? found->second.texture : rhi::Texture{});
        if (!texture) return std::unexpected(texture.error());
        if (found == sprites_.end()) {
            auto sampler = device_->create(mesh::gpu::sampler_of(*picture));
            if (!sampler) {
                device_->destroy(*texture);
                return std::unexpected(sampler.error());
            }
            sprites_.emplace(picture, Sprite{*texture, *sampler});
        }
        picturing_.push_back(picture);
        ++last_.uploaded;
    }
    struct SeenUniforms {
        Row view[4], view_before[4], projection[4], frame, shape, moment;
    } seen{};
    struct BatchUniforms {
        Row projection[4], inverse[4], frame, picture, whole, rule;
    } told{};
    const Mat4& before = instant.seen_before ? instant.seen_before->view : view.view;
    for (int row = 0; row < 4; ++row) {
        seen.view[row] = row_of(view.view, row), seen.view_before[row] = row_of(before, row);
        seen.projection[row] = told.projection[row] = row_of(view.projection, row), told.inverse[row] = row_of(*inverse, row);
    }
    // Pixels of a unit at a distance of 1, up and across.
    const float up = std::abs(view.projection.at(1, 1)) * static_cast<float>(height) * 0.5f, across = std::abs(view.projection.at(0, 0)) * static_cast<float>(width) * 0.5f;
    seen.frame = {static_cast<float>(width), static_cast<float>(height), up, across};
    // With no moment nothing goes: the instant before is this one, and `view` had it so.
    seen.moment = {instant.at, moment ? instant.before : instant.at, particle::laid_apart, particle::put_there};
    list.begin_render({light, rhi::LoadOp::load});
    list.set_viewport(0, 0, static_cast<float>(width), static_cast<float>(height));
    for (const Run& run : runs_) {
        const Batch& batch = batches[run.batch];
        const bool over = batch.blend == Blend::over;
        const Sprite* sprite = batch.sprite ? &sprites_.at(batch.sprite) : nullptr;
        const float sizes = batch.sprite ? static_cast<float>(std::min(static_cast<std::uint32_t>(batch.sprite->sizes.size()),
                                                                        rhi::levels_of(static_cast<std::uint32_t>(batch.sprite->width), static_cast<std::uint32_t>(batch.sprite->height))))
                                         : 0.0f;
        const mesh::Texture::Seen& whole = wholes_[run.batch];
        seen.shape = told.rule = {whole.cover, sprite ? 1.0f : 0.0f, particle::spot_from, particle::spot_whole};
        told.frame = {static_cast<float>(width), static_cast<float>(height), batch.soft, over ? 1.0f : 0.0f};
        told.picture = {sprite ? 1.0f : 0.0f, sizes, sprite ? static_cast<float>(batch.sprite->width) : 0.0f, up};
        told.whole = {whole.light.x, whole.light.y, whole.light.z, 0};
        list.set_pipeline(over ? laid_ : added_);
        list.push_uniforms(rhi::Stage::vertex, 0, seen);
        list.push_uniforms(rhi::Stage::fragment, 0, told);
        list.bind_texture(rhi::Stage::fragment, 0, surface, nearest_);
        // A run with no picture reads none: the surface stands in the slot.
        list.bind_texture(rhi::Stage::fragment, 1, sprite ? sprite->texture : surface, sprite ? sprite->sampler : nearest_);
        for (std::uint32_t moment_of = 0; moment_of < moments; ++moment_of) list.bind_vertex_buffer(moment_of, particles_, static_cast<std::uint32_t>(run.at[moment_of] * sizeof(Particle)));
        list.draw(corners, run.count);
    }
    list.end_render();
    return {};
}

}  // namespace mrender::particle::gpu
