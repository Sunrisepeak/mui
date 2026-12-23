// mlibs.rhi:shared — one device that several threads draw on.
//
//     rhi::SharedDevice shared(*device);
//     std::jthread one([&] { draw(shared, frame(0)); }), other([&] { draw(shared, frame(1)); });
//
// A Device is used from one thread at a time. What a thread makes ready — command lists, a frame's numbers — needs no
// device, and is most of its time; each call here has the device to itself for as long as it takes. A thread that waits —
// for a submission, for a picture read back — leaves the device to the others meanwhile.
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
    [[nodiscard]] Result<bool> finished(Submission s) override { const std::scoped_lock one(mutex_); return device_.finished(s); }
    [[nodiscard]] Result<void> wait(Submission s) override {
        return until([&] { return device_.finished(s); });
    }
    // Every submission so far, whoever's: not those the others make meanwhile.
    [[nodiscard]] Result<void> wait_idle() override {
        const Submission so_far = [&] { const std::scoped_lock one(mutex_); return last_; }();
        return so_far.id == 0 ? Result<void>{} : wait(so_far);
    }

protected:
    Result<Buffer> make(const BufferDesc& d) override { const std::scoped_lock one(mutex_); return device_.create(d); }
    Result<Texture> make(const TextureDesc& d) override { const std::scoped_lock one(mutex_); return device_.create(d); }
    Result<Sampler> make(const SamplerDesc& d) override { const std::scoped_lock one(mutex_); return device_.create(d); }
    Result<GraphicsPipeline> make(const GraphicsPipelineDesc& d) override { const std::scoped_lock one(mutex_); return device_.create(d); }
    Result<ComputePipeline> make(const ComputePipelineDesc& d) override { const std::scoped_lock one(mutex_); return device_.create(d); }
    Result<Submission> run(const CommandList& list) override {
        const std::scoped_lock one(mutex_);
        auto given = device_.submit(list);
        if (given) last_ = *given;
        return given;
    }
    Result<void> fetch(Texture t, Region region, std::span<std::byte> out) override {
        const auto asked = [&] {
            const std::scoped_lock one(mutex_);
            auto begun = device_.begin_read(t, region);
            if (begun && begun->id == 0)  // in one step only
                if (auto read = device_.read(t, region, out); !read) begun = std::unexpected(read.error());
            return begun;
        }();
        if (!asked) return std::unexpected(asked.error());
        if (asked->id == 0) return {};
        return until([&] { return device_.end_read(*asked, out); });
    }
    Result<Reading> begin_fetch(Texture t, Region region, std::uint32_t) override { const std::scoped_lock one(mutex_); return device_.begin_read(t, region); }
    Result<bool> end_fetch(Reading r, std::span<std::byte> out) override { const std::scoped_lock one(mutex_); return device_.end_read(r, out); }
    Result<void> fetch(Buffer b, std::uint32_t offset, std::span<std::byte> out) override { const std::scoped_lock one(mutex_); return device_.read(b, offset, out); }
    Result<bool> show(Texture frame) override { const std::scoped_lock one(mutex_); return device_.present(frame); }

private:
    // Asked again and again, the device let go between, until it is so.
    Result<void> until(const auto& so) {
        while (true) {
            {
                const std::scoped_lock one(mutex_);
                const Result<bool> now = so();
                if (!now) return std::unexpected(now.error());
                if (*now) return {};
            }
            std::this_thread::sleep_for(std::chrono::microseconds(200));
        }
    }

    Device&            device_;
    mutable std::mutex mutex_;
    Submission         last_{};
};

}  // namespace mlibs::rhi
