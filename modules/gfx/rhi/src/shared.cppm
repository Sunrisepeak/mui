// mlibs.rhi:shared — one device that several threads draw on.
//
//     rhi::SharedDevice shared(*device);
//     std::jthread one([&] { draw(shared, frame(0)); }), other([&] { draw(shared, frame(1)); });
//
// A Device is used from one thread at a time. What a thread makes ready — command lists, a frame's numbers — needs no
// device, and is most of its time; each call here has the device to itself for as long as it takes, a `read` or a `wait`
// until the device is done.
export module mlibs.rhi.api:shared;

import std;
import :types;
import :commands;
import :device;

export namespace mlibs::rhi {

class SharedDevice final : public Device {
public:
    // `device` outlives this, and is used through this alone while it is here.
    explicit SharedDevice(Device& device) noexcept : device_(device) {}

    [[nodiscard]] const Caps& caps() const noexcept override { return device_.caps(); }
    void destroy(Buffer b) noexcept override { const std::scoped_lock one(mutex_); device_.destroy(b); }
    void destroy(Texture t) noexcept override { const std::scoped_lock one(mutex_); device_.destroy(t); }
    void destroy(Sampler s) noexcept override { const std::scoped_lock one(mutex_); device_.destroy(s); }
    void destroy(GraphicsPipeline p) noexcept override { const std::scoped_lock one(mutex_); device_.destroy(p); }
    void destroy(ComputePipeline p) noexcept override { const std::scoped_lock one(mutex_); device_.destroy(p); }
    [[nodiscard]] std::size_t live() const noexcept override { const std::scoped_lock one(mutex_); return device_.live(); }
    [[nodiscard]] std::optional<BufferDesc> describe(Buffer b) const noexcept override { const std::scoped_lock one(mutex_); return device_.describe(b); }
    [[nodiscard]] std::optional<TextureDesc> describe(Texture t) const noexcept override { const std::scoped_lock one(mutex_); return device_.describe(t); }
    [[nodiscard]] bool exists(Sampler s) const noexcept override { const std::scoped_lock one(mutex_); return device_.exists(s); }
    [[nodiscard]] std::optional<GraphicsPipelineInfo> describe(GraphicsPipeline p) const noexcept override { const std::scoped_lock one(mutex_); return device_.describe(p); }
    [[nodiscard]] std::optional<ComputePipelineInfo> describe(ComputePipeline p) const noexcept override { const std::scoped_lock one(mutex_); return device_.describe(p); }
    [[nodiscard]] Result<void> wait(Submission s) override { const std::scoped_lock one(mutex_); return device_.wait(s); }
    [[nodiscard]] Result<void> wait_idle() override { const std::scoped_lock one(mutex_); return device_.wait_idle(); }

protected:
    Result<Buffer> make(const BufferDesc& d) override { const std::scoped_lock one(mutex_); return device_.create(d); }
    Result<Texture> make(const TextureDesc& d) override { const std::scoped_lock one(mutex_); return device_.create(d); }
    Result<Sampler> make(const SamplerDesc& d) override { const std::scoped_lock one(mutex_); return device_.create(d); }
    Result<GraphicsPipeline> make(const GraphicsPipelineDesc& d) override { const std::scoped_lock one(mutex_); return device_.create(d); }
    Result<ComputePipeline> make(const ComputePipelineDesc& d) override { const std::scoped_lock one(mutex_); return device_.create(d); }
    Result<Submission> run(const CommandList& list) override { const std::scoped_lock one(mutex_); return device_.submit(list); }
    Result<void> fetch(Texture t, Region region, std::span<std::byte> out) override { const std::scoped_lock one(mutex_); return device_.read(t, region, out); }
    Result<void> fetch(Buffer b, std::uint32_t offset, std::span<std::byte> out) override { const std::scoped_lock one(mutex_); return device_.read(b, offset, out); }
    Result<bool> show(Texture frame) override { const std::scoped_lock one(mutex_); return device_.present(frame); }

private:
    Device&            device_;
    mutable std::mutex mutex_;
};

}  // namespace mlibs::rhi
