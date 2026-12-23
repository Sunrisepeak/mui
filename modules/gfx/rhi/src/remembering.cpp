module mlibs.rhi.api;

import std;
import mlibs.memory;

namespace mlibs::rhi {

void Remembering::destroy(Buffer b) noexcept {
    if (buffers_.contains(b)) released(wire::Kind::buffer, b.index), buffers_.erase(b);
}
void Remembering::destroy(Texture t) noexcept {
    if (textures_.contains(t)) released(wire::Kind::texture, t.index), textures_.erase(t);
}
void Remembering::destroy(Sampler s) noexcept {
    if (samplers_.contains(s)) released(wire::Kind::sampler, s.index), samplers_.erase(s);
}
void Remembering::destroy(GraphicsPipeline p) noexcept {
    if (graphics_.contains(p)) released(wire::Kind::graphics, p.index), graphics_.erase(p);
}
void Remembering::destroy(ComputePipeline p) noexcept {
    if (compute_.contains(p)) released(wire::Kind::compute, p.index), compute_.erase(p);
}

std::size_t Remembering::live() const noexcept { return buffers_.size() + textures_.size() + samplers_.size() + graphics_.size() + compute_.size(); }

std::optional<BufferDesc> Remembering::describe(Buffer b) const noexcept {
    const auto* d = buffers_.get(b);
    return d ? std::optional(*d) : std::nullopt;
}
std::optional<TextureDesc> Remembering::describe(Texture t) const noexcept {
    const auto* d = textures_.get(t);
    return d ? std::optional(*d) : std::nullopt;
}
bool Remembering::exists(Sampler s) const noexcept { return samplers_.contains(s); }
std::optional<GraphicsPipelineInfo> Remembering::describe(GraphicsPipeline p) const noexcept {
    const auto* d = graphics_.get(p);
    return d ? std::optional(*d) : std::nullopt;
}
std::optional<ComputePipelineInfo> Remembering::describe(ComputePipeline p) const noexcept {
    const auto* d = compute_.get(p);
    return d ? std::optional(*d) : std::nullopt;
}

std::optional<Sampler> Remembering::remember_sampler(const SamplerDesc& d, MadeSampler made) {
    return remember(samplers_, d, [&](std::uint32_t at) {
        return made(at, static_cast<std::uint32_t>(d.min), static_cast<std::uint32_t>(d.mag), static_cast<std::uint32_t>(d.u), static_cast<std::uint32_t>(d.v),
                    static_cast<std::uint32_t>(d.between));
    });
}

void Remembering::release_all() noexcept {
    buffers_.for_each([this](Buffer b, BufferDesc&) { released(wire::Kind::buffer, b.index); });
    textures_.for_each([this](Texture t, TextureDesc&) { released(wire::Kind::texture, t.index); });
    samplers_.for_each([this](Sampler s, SamplerDesc&) { released(wire::Kind::sampler, s.index); });
    graphics_.for_each([this](GraphicsPipeline p, GraphicsPipelineInfo&) { released(wire::Kind::graphics, p.index); });
    compute_.for_each([this](ComputePipeline p, ComputePipelineInfo&) { released(wire::Kind::compute, p.index); });
}

}  // namespace mlibs::rhi
