// The device: resources remembered by description (what validation reads),
// each made in the page under its slot index; a submission encoded as rhi's
// wire words and handed to the page in one call.
module mrender.rhi.webgpu.api;

import std;
import mlibs.message;
import mlibs.memory;
import mlibs.rhi;
import :page;

namespace mrender::rhi::webgpu { using namespace mlibs::rhi; }  // the interface it implements
namespace mrender::rhi::webgpu {

namespace {

bool alive = false;  // one device in a page at a time: the page's tables are its

class WebGpuDevice final : public Remembering {
public:
    WebGpuDevice(Caps caps, bool canvas) : caps_(std::move(caps)), canvas_(canvas) { alive = true; }

    ~WebGpuDevice() override {
        release_all();
        alive = false;
    }

    const Caps& caps() const noexcept override { return caps_; }

    Result<void> wait(Submission) override { return wait_idle(); }

    Result<void> wait_idle() override {
        // Unable to wait (-1): the queue runs every submission in order, and
        // what each reads was copied when it was submitted.
        const int r = page::wait();
        if (auto e = reported(); !e) return e;
        if (r == 0) return fail(Errc::device_lost, "WebGPU: waiting for the queue failed");
        return {};
    }

protected:
    void released(wire::Kind kind, std::uint32_t slot) noexcept override { page::destroy(kind, slot); }

    Result<Buffer> make(const BufferDesc& d) override {
        const auto b = remember(buffers_, BufferDesc{d.size, d.usage, {}}, [&](std::uint32_t at) { return page::buffer(at, d.size, static_cast<std::uint32_t>(d.usage), d.label); });
        if (!b) return fail(Errc::backend, mlibs::message::format("WebGPU: creating a buffer of {} bytes: {}", d.size, page::error()));
        return *b;
    }

    Result<Texture> make(const TextureDesc& d) override {
        if (d.samples != 1 && d.samples != 4)
            return fail(Errc::unsupported, mlibs::message::format("WebGPU multisamples 4 samples a texel, not {}", d.samples));
        const auto t = remember(textures_, TextureDesc{d.format, d.width, d.height, d.usage, {}, d.samples, d.levels}, [&](std::uint32_t at) {
            return page::texture(at, static_cast<std::uint32_t>(d.format), d.width, d.height, static_cast<std::uint32_t>(d.usage), d.samples, d.levels, d.label);
        });
        if (!t) return fail(Errc::backend, mlibs::message::format("WebGPU: creating a {}×{} {} texture: {}", d.width, d.height, name(d.format), page::error()));
        return *t;
    }

    Result<Sampler> make(const SamplerDesc& d) override {
        const auto s = remember_sampler(d, page::sampler);
        if (!s) return fail(Errc::backend, mlibs::message::format("WebGPU: creating a sampler: {}", page::error()));
        return *s;
    }

    Result<GraphicsPipeline> make(const GraphicsPipelineDesc& d) override {
        if (d.samples != 1 && d.samples != 4)
            return fail(Errc::unsupported, mlibs::message::format("WebGPU multisamples 4 samples a texel, not {}", d.samples));
        const ShaderCode* vs = d.vertex->code_for(ShaderFormat::wgsl);
        const ShaderCode* fs = d.fragment->code_for(ShaderFormat::wgsl);
        words_.clear();
        wire::encode(d, words_);
        const std::string_view label = d.label.empty() ? d.fragment->entry : d.label;
        const auto p = remember(graphics_, info_of(d), [&](std::uint32_t at) { return page::graphics(at, words_, vs->bytes, d.vertex->entry, fs->bytes, d.fragment->entry, label); });
        if (!p) return fail(Errc::backend, mlibs::message::format("WebGPU: creating the pipeline {}: {}", label, page::error()));
        return *p;
    }

    Result<ComputePipeline> make(const ComputePipelineDesc& d) override {
        const ShaderCode* cs = d.shader->code_for(ShaderFormat::wgsl);
        words_.clear();
        wire::encode(d, words_);
        const std::string_view label = d.label.empty() ? d.shader->entry : d.label;
        const auto p = remember(compute_, ComputePipelineInfo{counts(*d.shader)}, [&](std::uint32_t at) { return page::compute(at, words_, cs->bytes, d.shader->entry, label); });
        if (!p) return fail(Errc::backend, mlibs::message::format("WebGPU: creating the compute pipeline {}: {}", label, page::error()));
        return *p;
    }

    Result<Submission> run(const CommandList& list) override {
        // WebGPU writes buffers four bytes at a time: an upload starts on a
        // multiple of 4, and ends on one or at the buffer's end (its GPU
        // buffer's size was rounded up to one).
        const auto commands = list.commands();
        for (std::size_t i = 0; i < commands.size(); ++i)
            if (const auto* u = std::get_if<cmd::UploadBuffer>(&commands[i])) {
                const std::uint32_t size = buffers_.get(u->buffer)->size;
                const std::size_t end = std::size_t{u->offset} + u->data.size();
                if (u->offset % 4 != 0 || (u->data.size() % 4 != 0 && end != size))
                    return fail(Errc::unsupported, mlibs::message::format("command {} (upload_buffer): WebGPU writes buffers 4 bytes at a time; bytes {}–{} of "
                                                               "a buffer of {} neither start and end on a multiple of 4 nor end the buffer",
                                                               i, u->offset, end, size));
            }
        if (auto e = reported(); !e) return std::unexpected(e.error());
        words_.clear();
        wire::encode(list, words_);
        if (!page::run(words_)) return fail(Errc::backend, mlibs::message::format("WebGPU: {}", page::error()));
        return Submission{next_++};
    }

    Result<void> fetch(Texture t, Region region, std::span<std::byte> out) override {
        if (textures_.get(t)->format == Format::d32_float_s8)
            return fail(Errc::unsupported, "WebGPU reads a depth and stencil texture's depth alone (d32_float_s8 is read neither whole nor by rhi)");
        if (!page::suspends()) return cannot_wait();
        const int r = page::read(t.index, region.x, region.y, region.width, region.height, out);
        if (auto e = reported(); !e) return e;
        if (r != 1) return fail(Errc::backend, "WebGPU: reading the texture back failed");
        return {};
    }

    Result<void> fetch(Buffer b, std::uint32_t offset, std::span<std::byte> out) override {
        if (!page::suspends()) return cannot_wait();
        const int r = page::read(b.index, offset, out);
        if (auto e = reported(); !e) return e;
        if (r != 1) return fail(Errc::backend, "WebGPU: reading the buffer back failed");
        return {};
    }

    Result<bool> show(Texture frame) override {
        if (!canvas_) return fail(Errc::unsupported, "present: the device was made for no canvas (mrender::rhi::webgpu::Options::canvas)");
        if (auto e = reported(); !e) return std::unexpected(e.error());
        const int r = page::present(frame.index);
        if (r < 0) return fail(Errc::backend, mlibs::message::format("WebGPU: presenting: {}", page::error()));
        return r == 1;
    }

private:
    // What WebGPU reported since the last call: asynchronous, so it belongs
    // to some earlier call; said by this one.
    static Result<void> reported() {
        std::string e = page::error();
        if (e.empty()) return {};
        return fail(page::lost() ? Errc::device_lost : Errc::backend, mlibs::message::format("WebGPU: {}", e));
    }

    static Result<void> cannot_wait() {
        return fail(Errc::unsupported, "reading back from WebGPU waits for the GPU, and this program was not linked to wait (-sASYNCIFY or -sJSPI)");
    }

    Caps                                                   caps_;
    bool                                                   canvas_ = false;
    std::vector<std::uint32_t>                             words_;
    std::uint64_t                                          next_ = 1;
};

}  // namespace

Result<std::unique_ptr<Device>> create(const Options& options) {
    auto adapter = page::device();
    if (!adapter) return fail(Errc::unsupported, std::move(adapter.error()));
    if (alive) return fail(Errc::unsupported, "a WebGPU device of this page's is alive: one at a time");
    if (!options.canvas.empty() && !page::canvas(options.canvas))
        return fail(Errc::unsupported, mlibs::message::format("WebGPU: the canvas {}: {}", options.canvas, page::error()));
    Caps caps;
    caps.backend = Backend::webgpu;
    caps.device = adapter->name;
    caps.formats = formats({ShaderFormat::wgsl});
    caps.software = adapter->software;
    // WebGPU does not say it: by the adapter's name (rhi::subpixel_bits_of; red 107). An adapter that names nothing
    // (the page's "WebGPU") and is a fallback is SwiftShader: Chrome's only fallback adapter.
    caps.subpixel_bits = adapter->software && adapter->name == "WebGPU" ? 4 : subpixel_bits_of(caps.device);
    caps.compute = true;
    caps.max_texture_size = adapter->max_texture;
    caps.max_samples = 4;  // WebGPU's one count beside 1
    caps.depth = adapter->depth_stencil;
    caps.bc7 = adapter->bc7, caps.etc2 = adapter->etc2, caps.astc = adapter->astc;
    // Every WebGPU has eight colour attachments a pass and 32 bytes a sample of them: rhi's four of any of its formats fit.
    caps.max_color_targets = max_color_targets;
    return std::unique_ptr<Device>(std::make_unique<WebGpuDevice>(std::move(caps), !options.canvas.empty()));
}

bool available() { return page::device().has_value(); }

bool can_wait() { return page::suspends(); }

bool lost() { return page::lost(); }

}  // namespace mrender::rhi::webgpu
