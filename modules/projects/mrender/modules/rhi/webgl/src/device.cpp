// The device: resources remembered by description (what validation reads),
// each made in the page under its slot index; a submission encoded as rhi's
// wire words and handed to the page in one call. What WebGL2 cannot do is
// refused here, before the page sees it.
module mrender.rhi.webgl.api;

import std;
import mlibs.message;
import mlibs.memory;
import mlibs.rhi;
import :page;

namespace mrender::rhi::webgl { using namespace mlibs::rhi; }  // the interface it implements
namespace mrender::rhi::webgl {

namespace {

bool alive = false;  // one device in a page at a time: the page's tables are its

class WebGlDevice final : public Remembering {
public:
    WebGlDevice(Caps caps, page::Context context, bool canvas) : caps_(std::move(caps)), context_(std::move(context)), canvas_(canvas) {
        alive = true;
    }

    ~WebGlDevice() override {
        page::close();  // the context and everything made in it
        alive = false;
    }

    const Caps& caps() const noexcept override { return caps_; }

    // WebGL2 is synchronous: what a caller can see of a submission (a
    // readback) comes after it in GL's order. Nothing to wait for — but GL's
    // errors of the work so far are read (a caller that waits wants to know).
    Result<void> wait(Submission) override { return settled(); }
    Result<void> wait_idle() override { return settled(); }

protected:
    void released(wire::Kind kind, std::uint32_t slot) noexcept override { page::destroy(kind, slot); }

    Result<Buffer> make(const BufferDesc& d) override {
        if (has(d.usage, BufferUsage::storage_read) || has(d.usage, BufferUsage::compute_read) || has(d.usage, BufferUsage::compute_write))
            return fail(Errc::unsupported, "WebGL2 has no storage buffers");
        if (has(d.usage, BufferUsage::index) && d.usage != BufferUsage::index)
            return fail(Errc::unsupported, "WebGL2 binds a buffer as indices or as anything else, never both");
        const auto b = remember(buffers_, BufferDesc{d.size, d.usage, {}}, [&](std::uint32_t at) { return page::buffer(at, d.size, static_cast<std::uint32_t>(d.usage)); });
        if (!b) return fail(Errc::backend, mlibs::message::format("WebGL2: creating a buffer of {} bytes: {}", d.size, page::error()));
        return *b;
    }

    Result<Texture> make(const TextureDesc& d) override {
        if (has(d.usage, TextureUsage::storage_read) || has(d.usage, TextureUsage::compute_read) || has(d.usage, TextureUsage::compute_write))
            return fail(Errc::unsupported, "WebGL2 has no storage textures");
        if (has(d.usage, TextureUsage::color_target)) {
            const bool half = d.format == Format::rgba16_float, single = d.format == Format::r32_float;
            if ((half && !context_.color_half_float) || (single && !context_.color_float))
                return fail(Errc::unsupported, mlibs::message::format("{} renders to no {} target (EXT_color_buffer_float)", caps_.device, name(d.format)));
        }
        const auto t = remember(textures_, TextureDesc{d.format, d.width, d.height, d.usage, {}, d.samples, d.levels}, [&](std::uint32_t at) {
            return page::texture(at, static_cast<std::uint32_t>(d.format), d.width, d.height, d.samples, d.levels);
        });
        if (!t) return fail(Errc::backend, mlibs::message::format("WebGL2: creating a {}×{} {} texture: {}", d.width, d.height, name(d.format), page::error()));
        return *t;
    }

    Result<Sampler> make(const SamplerDesc& d) override {
        const auto s = remember_sampler(d, page::sampler);
        if (!s) return fail(Errc::backend, mlibs::message::format("WebGL2: creating a sampler: {}", page::error()));
        return *s;
    }

    Result<GraphicsPipeline> make(const GraphicsPipelineDesc& d) override {
        for (const ShaderDesc* s : {d.vertex, d.fragment})
            if (s->storage_textures || s->storage_buffers)
                return fail(Errc::unsupported, mlibs::message::format("`{}` reads storage, which WebGL2 has not", s->entry));
        const ShaderCode* vs = d.vertex->code_for(ShaderFormat::essl);
        const ShaderCode* fs = d.fragment->code_for(ShaderFormat::essl);
        words_.clear();
        wire::encode(d, words_);
        const std::string_view label = d.label.empty() ? d.fragment->entry : d.label;
        const auto p = remember(graphics_, info_of(d), [&](std::uint32_t at) { return page::graphics(at, words_, vs->bytes, fs->bytes, label); });
        if (!p) return fail(Errc::backend, mlibs::message::format("WebGL2: creating the pipeline {}: {}", label, page::error()));
        return *p;
    }

    Result<ComputePipeline> make(const ComputePipelineDesc&) override {
        return fail(Errc::unsupported, "WebGL2 has no compute shaders");  // Device::create says so first (Caps::compute)
    }

    Result<Submission> run(const CommandList& list) override {
        if (auto e = reported(); !e) return std::unexpected(e.error());
        words_.clear();
        wire::encode(list, words_);
        if (!page::run(words_)) return fail(page::lost() ? Errc::device_lost : Errc::backend, mlibs::message::format("WebGL2: {}", page::error()));
        return Submission{next_++};
    }

    Result<void> fetch(Texture t, Region region, std::span<std::byte> out) override {
        const TextureDesc& d = *textures_.get(t);
        if (is_depth(d.format)) return fail(Errc::unsupported, "WebGL2 reads no depth back");
        if (d.samples > 1) return fail(Errc::unsupported, "a multisampled target is read through the texture it resolves into");
        if ((d.format == Format::rgba16_float || d.format == Format::r32_float) && !context_.color_float)
            return fail(Errc::unsupported, mlibs::message::format("{} reads no {} back (EXT_color_buffer_float)", caps_.device, name(d.format)));
        if (!page::read(t.index, region.x, region.y, region.width, region.height, out))
            return fail(Errc::backend, mlibs::message::format("WebGL2: reading the texture back: {}", page::error()));
        return {};
    }

    Result<void> fetch(Buffer b, std::uint32_t offset, std::span<std::byte> out) override {
        if (!page::read(b.index, offset, out)) return fail(Errc::backend, mlibs::message::format("WebGL2: reading the buffer back: {}", page::error()));
        return {};
    }

    Result<bool> show(Texture frame) override {
        if (!canvas_) return fail(Errc::unsupported, "present: the device was made for no canvas (mrender::rhi::webgl::Options::canvas)");
        if (auto e = reported(); !e) return std::unexpected(e.error());
        const int r = page::present(frame.index);
        if (r < 0) return fail(Errc::backend, mlibs::message::format("WebGL2: presenting: {}", page::error()));
        return r == 1;
    }

private:
    static Result<void> settled() {
        if (!page::settle()) return fail(page::lost() ? Errc::device_lost : Errc::backend, mlibs::message::format("WebGL2: {}", page::error()));
        return reported();
    }
    static Result<void> reported() {
        std::string e = page::error();
        if (e.empty()) return {};
        return fail(page::lost() ? Errc::device_lost : Errc::backend, mlibs::message::format("WebGL2: {}", e));
    }

    Caps                                               caps_;
    page::Context                                      context_;
    bool                                               canvas_ = false;
    std::vector<std::uint32_t>                         words_;
    std::uint64_t                                      next_ = 1;
};

}  // namespace

Result<std::unique_ptr<Device>> create(const Options& options) {
    if (alive) return fail(Errc::unsupported, "a WebGL2 device of this page's is alive: one at a time");
    auto context = page::open(options.canvas);
    if (!context) return fail(Errc::unsupported, std::move(context.error()));
    page::checked(options.checked);
    Caps caps;
    caps.backend = Backend::webgl;
    caps.device = context->name;
    caps.formats = formats({ShaderFormat::essl});
    caps.software = context->software;
    caps.subpixel_bits = subpixel_bits_of(caps.device);  // WebGL2 does not say it (rhi::subpixel_bits_of; red 107)
    caps.compute = false;
    caps.max_texture_size = context->max_texture;
    const std::uint32_t n = context->max_samples;  // rhi's counts: 1, 2, 4, 8
    caps.max_samples = n >= 8 ? 8 : n >= 4 ? 4 : n >= 2 ? 2 : 1;
    caps.depth = true;  // DEPTH_COMPONENT32F and DEPTH32F_STENCIL8 are WebGL2's own
    caps.max_color_targets = std::clamp(context->draw_buffers, 1u, max_color_targets);  // WebGL2 has four at the least
    caps.independent_blend = context->indexed_blend;
    caps.bc7 = context->bc7, caps.etc2 = context->etc2, caps.astc = context->astc;
    return std::unique_ptr<Device>(std::make_unique<WebGlDevice>(std::move(caps), std::move(*context), !options.canvas.empty()));
}

bool lost() { return page::lost(); }

}  // namespace mrender::rhi::webgl
