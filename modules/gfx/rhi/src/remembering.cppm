// openmui.rhi:remembering — a device whose things are made somewhere else (a page: rhi.webgpu, rhi.webgl) under
// slot numbers given here. What each was described as is kept — what validation reads (`describe`, `live`) — and
// destroying one tells the other side.
export module mlibs.rhi.api:remembering;

import std;
import mlibs.memory;
import :types;
import :device;
import :wire;

export namespace mlibs::rhi {

class Remembering : public Device {
public:
    void destroy(Buffer b) noexcept override;
    void destroy(Texture t) noexcept override;
    void destroy(Sampler s) noexcept override;
    void destroy(GraphicsPipeline p) noexcept override;
    void destroy(ComputePipeline p) noexcept override;
    [[nodiscard]] std::size_t live() const noexcept override;
    [[nodiscard]] std::optional<BufferDesc> describe(Buffer b) const noexcept override;
    [[nodiscard]] std::optional<TextureDesc> describe(Texture t) const noexcept override;
    [[nodiscard]] bool exists(Sampler s) const noexcept override;
    [[nodiscard]] std::optional<GraphicsPipelineInfo> describe(GraphicsPipeline p) const noexcept override;
    [[nodiscard]] std::optional<ComputePipelineInfo> describe(ComputePipeline p) const noexcept override;

protected:
    // The other side's: what its slot `slot` of `kind` holds is destroyed.
    virtual void released(wire::Kind kind, std::uint32_t slot) noexcept = 0;
    // Everything still remembered, released (a device that lets the whole other side go at once need not).
    void release_all() noexcept;
    // Remembered as described and made on the other side by `made(slot)`; forgotten again where that could not
    // (nullopt).
    template <class Described, class Tag, class Made>
    [[nodiscard]] static std::optional<memory::Handle<Tag>> remember(memory::SlotMap<Described, Tag>& map, Described described, Made&& made) {
        const memory::Handle<Tag> handle = map.insert(std::move(described));
        if (made(handle.index)) return handle;
        map.erase(handle);
        return std::nullopt;
    }

    // The same for a sampler, whose whole description crosses as numbers: its filters and address modes as rhi
    // numbers them.
    using MadeSampler = bool (*)(std::uint32_t slot, std::uint32_t min, std::uint32_t mag, std::uint32_t u, std::uint32_t v, std::uint32_t between);
    [[nodiscard]] std::optional<Sampler> remember_sampler(const SamplerDesc& d, MadeSampler made);

    memory::SlotMap<BufferDesc, BufferTag>                     buffers_;
    memory::SlotMap<TextureDesc, TextureTag>                   textures_;
    memory::SlotMap<SamplerDesc, SamplerTag>                   samplers_;
    memory::SlotMap<GraphicsPipelineInfo, GraphicsPipelineTag> graphics_;
    memory::SlotMap<ComputePipelineInfo, ComputePipelineTag>   compute_;
};

}  // namespace mlibs::rhi
