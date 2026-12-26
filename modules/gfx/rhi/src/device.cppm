// openmui.rhi:device — what a backend implements (architecture §8.2).
//
// A Device creates resources from descriptions and runs command lists. Its
// virtual functions are per resource and per submission, never per draw. The
// public entry points check before the backend sees anything: descriptions
// (`check`), every command of a list against the resources it names
// (`validate`), readback sizes — so a backend translates only well-formed
// work, and a mistake is an Errc::invalid naming the command, not a driver
// crash.
export module mlibs.rhi.api:device;

import std;
import :types;
import :commands;

export namespace mlibs::rhi {

class Device {
public:
    Device() = default;
    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;
    virtual ~Device() = default;

    [[nodiscard]] virtual const Caps& caps() const noexcept = 0;

    [[nodiscard]] Result<Buffer> create(const BufferDesc& d);
    [[nodiscard]] Result<Texture> create(const TextureDesc& d);
    [[nodiscard]] Result<Sampler> create(const SamplerDesc& d) { return make(d); }
    [[nodiscard]] Result<GraphicsPipeline> create(const GraphicsPipelineDesc& d);
    [[nodiscard]] Result<ComputePipeline> create(const ComputePipelineDesc& d);

    // Destroying what a submission still uses is safe: the backend releases
    // it when the GPU is done with it. A stale handle is ignored.
    virtual void destroy(Buffer b) noexcept = 0;
    virtual void destroy(Texture t) noexcept = 0;
    virtual void destroy(Sampler s) noexcept = 0;
    virtual void destroy(GraphicsPipeline p) noexcept = 0;
    virtual void destroy(ComputePipeline p) noexcept = 0;

    // How many of the things made on it are not destroyed yet. A device outlives what is made on it: whoever owns it
    // asks here before it lets it go.
    [[nodiscard]] virtual std::size_t live() const noexcept = 0;

    // What a live handle was created as (nullopt: stale or never made). Labels
    // are not kept.
    [[nodiscard]] virtual std::optional<BufferDesc> describe(Buffer b) const noexcept = 0;
    [[nodiscard]] virtual std::optional<TextureDesc> describe(Texture t) const noexcept = 0;
    [[nodiscard]] virtual bool exists(Sampler s) const noexcept = 0;
    [[nodiscard]] virtual std::optional<GraphicsPipelineInfo> describe(GraphicsPipeline p) const noexcept = 0;
    [[nodiscard]] virtual std::optional<ComputePipelineInfo> describe(ComputePipeline p) const noexcept = 0;

    // Validates the list, then runs it; returns at once (wait() for it).
    [[nodiscard]] Result<Submission> submit(const CommandList& list);
    [[nodiscard]] virtual Result<void> wait(Submission s) = 0;
    [[nodiscard]] virtual Result<void> wait_idle() = 0;
    // Whether the device is done with it, nothing waited for — where the backend can tell; else it is waited for.
    [[nodiscard]] virtual Result<bool> finished(Submission s);

    // The texels of `region` (tightly packed rows) or the bytes of a buffer,
    // once every submission so far has finished writing them.
    [[nodiscard]] Result<void> read(Texture t, Region region, std::span<std::byte> out);
    [[nodiscard]] Result<std::vector<std::byte>> read(Texture t, Region region);
    [[nodiscard]] Result<void> read(Buffer b, std::uint32_t offset, std::span<std::byte> out);
    // The same of a texture in two steps, for a thread that has more to do: asked for now, taken once it is there. A reading
    // of no number (0): the backend reads in one step only (`read`).
    [[nodiscard]] Result<Reading> begin_read(Texture t, Region region);
    // Into `out`, the region's bytes: true, and the reading is over; false: it is not there yet, ask again.
    [[nodiscard]] Result<bool> end_read(Reading r, std::span<std::byte> out);

    // The window the device was made for (a backend's option) shows `frame`:
    // an rgba8 or bgra8 texture the device can sample, scaled to the window's
    // swapchain, after every submission so far. False: nothing shown (the
    // window is minimised, its swapchain not ready). Errc::unsupported: the
    // device was made for no window.
    [[nodiscard]] Result<bool> present(Texture frame);

protected:
    // A description already checked.
    virtual Result<Buffer> make(const BufferDesc& d) = 0;
    virtual Result<Texture> make(const TextureDesc& d) = 0;
    virtual Result<Sampler> make(const SamplerDesc& d) = 0;
    virtual Result<GraphicsPipeline> make(const GraphicsPipelineDesc& d) = 0;
    virtual Result<ComputePipeline> make(const ComputePipelineDesc& d) = 0;
    // A list already validated.
    virtual Result<Submission> run(const CommandList& list) = 0;
    // A region inside the texture, `out` exactly its size; a range inside the buffer.
    virtual Result<void> fetch(Texture t, Region region, std::span<std::byte> out) = 0;
    virtual Result<void> fetch(Buffer b, std::uint32_t offset, std::span<std::byte> out) = 0;
    // A region inside the texture, of `bytes`; a reading of this device.
    virtual Result<Reading> begin_fetch(Texture t, Region region, std::uint32_t bytes);
    virtual Result<bool> end_fetch(Reading r, std::span<std::byte> out);
    // A frame already checked; a device made for no window keeps this one.
    virtual Result<bool> show(Texture frame);
};

// What draws pictures no window shows: a device, or the CPU reference. A command that draws takes `--device auto`, `gpu`
// or `cpu` and hands the word to its program's `Drawers`: a backend's (mrender.rhi.sdl's `drawer`), or none.
struct Drawer {
    std::unique_ptr<Device> device;  // none: the reference
    std::string             name;    // what its backend calls the device ("NVIDIA GeForce RTX 4080"), or "cpu"
    std::string             why;     // `auto` with no device to draw on: why
};
using Drawers = std::function<std::expected<Drawer, std::string>(std::string_view asked)>;
// Where no device draws, and `why` not: the reference for `cpu` and `auto`, a refusal for `gpu` and any other word.
[[nodiscard]] std::expected<Drawer, std::string> without_device(std::string_view asked, std::string_view why);

// Every command of `list` against `device`'s resources: passes balanced and
// not nested, each command in the kind of pass it belongs to, handles live,
// usages declared, regions and ranges inside their resources, slots inside the
// bound pipeline's shaders' counts, a pipeline set before a draw or a
// dispatch, its vertex buffers bound. "" when it is right; otherwise the
// first problem, with the command's index and kind.
[[nodiscard]] std::string validate(const CommandList& list, const Device& device);

// The device things were made on, as whoever releases them holds it: moved, the one moved from no longer holds
// it — so what keeps handles moves member by member (they are values) and only the one holding the device
// releases them.
class MadeOn {
public:
    MadeOn() = default;
    MadeOn(Device* device) noexcept : device_(device) {}
    MadeOn(MadeOn&& other) noexcept : device_(std::exchange(other.device_, nullptr)) {}
    MadeOn& operator=(MadeOn&& other) noexcept {
        device_ = std::exchange(other.device_, nullptr);
        return *this;
    }
    Device* operator->() const noexcept { return device_; }
    operator Device*() const noexcept { return device_; }

private:
    Device* device_ = nullptr;
};

}  // namespace mlibs::rhi
