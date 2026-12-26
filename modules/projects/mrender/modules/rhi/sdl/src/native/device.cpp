// SDL_GPU for openmui.rhi.sdl: the one unit that uses SDL (imported as a
// module, mcpplibs.mwrap.sdl3). rhi's
// descriptions become SDL's create-infos, a validated CommandList becomes one
// SDL command buffer.
module mrender.rhi.sdl.api;

import std;
import mcpplibs.mwrap.sdl3;
import mlibs.memory;
import mlibs.rhi;
import mcpplibs.os;
import mlibs.trace;
using namespace mcpplibs::mwrap::sdl3::macros;

namespace mrender::rhi::sdl { using namespace mlibs::rhi; }  // the interface it implements
namespace mrender::rhi::sdl {

namespace {

std::string sdl_error(std::string_view what) {
    const char* e = SDL_GetError();
    return std::format("{}: {}", what, e && *e ? e : "SDL gave no reason");
}

// SDL loads its Vulkan loader library by a handle and a count with no lock of its own (SDL_Vulkan_LoadLibrary and
// _UnloadLibrary, which a device's making and its end each call): two devices made at once on two threads race there,
// and the one that loses is told "No supported SDL_GPU backend found!" (or the process crashes). A host with several
// windows begins one device on a thread for each, at about the same time, so a device is made and ended one at a time.
std::mutex& loader_mutex() {
    static std::mutex mutex;
    return mutex;
}

// ── vocabulary ───────────────────────────────────────────────────────────

// The formats SDL_GPU takes (WGSL and ESSL are the page's backends').
constexpr std::array<std::pair<ShaderFormat, SDL_GPUShaderFormat>, 5> shader_formats{{
    {ShaderFormat::spirv, SDL_GPU_SHADERFORMAT_SPIRV},
    {ShaderFormat::msl, SDL_GPU_SHADERFORMAT_MSL},
    {ShaderFormat::metallib, SDL_GPU_SHADERFORMAT_METALLIB},
    {ShaderFormat::dxbc, SDL_GPU_SHADERFORMAT_DXBC},
    {ShaderFormat::dxil, SDL_GPU_SHADERFORMAT_DXIL},
}};

SDL_GPUShaderFormat sdl_format(ShaderFormat f) {
    for (const auto& [ours, theirs] : shader_formats)
        if (ours == f) return theirs;
    return SDL_GPU_SHADERFORMAT_INVALID;
}

ShaderFormats ours(SDL_GPUShaderFormat bits) {
    ShaderFormats s;
    for (const auto& [o, theirs] : shader_formats)
        if (bits & theirs) s.add(o);
    return s;
}

std::optional<Backend> backend_of(std::string_view driver) {
    if (driver == "vulkan") return Backend::vulkan;
    if (driver == "metal") return Backend::metal;
    if (driver == "direct3d12") return Backend::d3d12;
    return std::nullopt;
}

const char* driver_of(Backend b) {
    switch (b) {
        case Backend::vulkan: return "vulkan";
        case Backend::metal: return "metal";
        case Backend::d3d12: return "direct3d12";
        case Backend::webgpu:
        case Backend::webgl: return "";  // a page's, not SDL's
    }
    return "";
}

SDL_GPUTextureFormat texture_format(Format f) {
    switch (f) {
        case Format::rgba8_unorm: return SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        case Format::bgra8_unorm: return SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
        case Format::r8_unorm: return SDL_GPU_TEXTUREFORMAT_R8_UNORM;
        case Format::rgba16_float: return SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
        case Format::r32_float: return SDL_GPU_TEXTUREFORMAT_R32_FLOAT;
        case Format::r32_uint: return SDL_GPU_TEXTUREFORMAT_R32_UINT;
        case Format::d32_float: return SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
        case Format::d32_float_s8: return SDL_GPU_TEXTUREFORMAT_D32_FLOAT_S8_UINT;
        case Format::bc7_unorm: return SDL_GPU_TEXTUREFORMAT_BC7_RGBA_UNORM;
        case Format::bc7_srgb: return SDL_GPU_TEXTUREFORMAT_BC7_RGBA_UNORM_SRGB;
        case Format::astc_4x4_unorm: return SDL_GPU_TEXTUREFORMAT_ASTC_4x4_UNORM;
        case Format::astc_4x4_srgb: return SDL_GPU_TEXTUREFORMAT_ASTC_4x4_UNORM_SRGB;
        case Format::etc2_rgba8_unorm:
        case Format::etc2_rgba8_srgb: break;  // SDL_GPU names no ETC2 format (Caps::etc2 is false)
    }
    return SDL_GPU_TEXTUREFORMAT_INVALID;
}

SDL_GPUSampleCount sample_count(std::uint32_t n) {
    switch (n) {
        case 2: return SDL_GPU_SAMPLECOUNT_2;
        case 4: return SDL_GPU_SAMPLECOUNT_4;
        case 8: return SDL_GPU_SAMPLECOUNT_8;
        default: return SDL_GPU_SAMPLECOUNT_1;
    }
}

SDL_GPUCompareOp compare_op(Compare c) {
    switch (c) {
        case Compare::never: return SDL_GPU_COMPAREOP_NEVER;
        case Compare::less: return SDL_GPU_COMPAREOP_LESS;
        case Compare::equal: return SDL_GPU_COMPAREOP_EQUAL;
        case Compare::less_equal: return SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
        case Compare::greater: return SDL_GPU_COMPAREOP_GREATER;
        case Compare::not_equal: return SDL_GPU_COMPAREOP_NOT_EQUAL;
        case Compare::greater_equal: return SDL_GPU_COMPAREOP_GREATER_OR_EQUAL;
        case Compare::always: return SDL_GPU_COMPAREOP_ALWAYS;
    }
    return SDL_GPU_COMPAREOP_ALWAYS;
}

SDL_GPULoadOp load_op(LoadOp l) {
    return l == LoadOp::clear ? SDL_GPU_LOADOP_CLEAR : l == LoadOp::load ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_DONT_CARE;
}

SDL_GPUTextureUsageFlags texture_usage(TextureUsage u) {
    SDL_GPUTextureUsageFlags f = 0;
    if (has(u, TextureUsage::sampled)) f |= SDL_GPU_TEXTUREUSAGE_SAMPLER;
    if (has(u, TextureUsage::color_target)) f |= SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    if (has(u, TextureUsage::storage_read)) f |= SDL_GPU_TEXTUREUSAGE_GRAPHICS_STORAGE_READ;
    if (has(u, TextureUsage::compute_read)) f |= SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_READ;
    if (has(u, TextureUsage::compute_write)) f |= SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_WRITE;
    if (has(u, TextureUsage::depth_target)) f |= SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
    return f;
}

SDL_GPUBufferUsageFlags buffer_usage(BufferUsage u) {
    SDL_GPUBufferUsageFlags f = 0;
    if (has(u, BufferUsage::vertex)) f |= SDL_GPU_BUFFERUSAGE_VERTEX;
    if (has(u, BufferUsage::index)) f |= SDL_GPU_BUFFERUSAGE_INDEX;
    if (has(u, BufferUsage::indirect)) f |= SDL_GPU_BUFFERUSAGE_INDIRECT;
    if (has(u, BufferUsage::storage_read)) f |= SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ;
    if (has(u, BufferUsage::compute_read)) f |= SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_READ;
    if (has(u, BufferUsage::compute_write)) f |= SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_WRITE;
    return f;
}

SDL_GPUFilter filter(Filter f) { return f == Filter::nearest ? SDL_GPU_FILTER_NEAREST : SDL_GPU_FILTER_LINEAR; }

SDL_GPUSamplerAddressMode address(AddressMode a) {
    switch (a) {
        case AddressMode::clamp: return SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        case AddressMode::repeat: return SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
        case AddressMode::mirror: return SDL_GPU_SAMPLERADDRESSMODE_MIRRORED_REPEAT;
    }
    return SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
}

SDL_GPUVertexElementFormat vertex_format(VertexFormat f) {
    switch (f) {
        case VertexFormat::float1: return SDL_GPU_VERTEXELEMENTFORMAT_FLOAT;
        case VertexFormat::float2: return SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
        case VertexFormat::float3: return SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
        case VertexFormat::float4: return SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4;
        case VertexFormat::ubyte4_norm: return SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM;
        case VertexFormat::uint1: return SDL_GPU_VERTEXELEMENTFORMAT_UINT;
    }
    return SDL_GPU_VERTEXELEMENTFORMAT_INVALID;
}

SDL_GPUBlendFactor blend_factor(BlendFactor f) {
    switch (f) {
        case BlendFactor::zero: return SDL_GPU_BLENDFACTOR_ZERO;
        case BlendFactor::one: return SDL_GPU_BLENDFACTOR_ONE;
        case BlendFactor::src_color: return SDL_GPU_BLENDFACTOR_SRC_COLOR;
        case BlendFactor::one_minus_src_color: return SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_COLOR;
        case BlendFactor::dst_color: return SDL_GPU_BLENDFACTOR_DST_COLOR;
        case BlendFactor::one_minus_dst_color: return SDL_GPU_BLENDFACTOR_ONE_MINUS_DST_COLOR;
        case BlendFactor::src_alpha: return SDL_GPU_BLENDFACTOR_SRC_ALPHA;
        case BlendFactor::one_minus_src_alpha: return SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        case BlendFactor::dst_alpha: return SDL_GPU_BLENDFACTOR_DST_ALPHA;
        case BlendFactor::one_minus_dst_alpha: return SDL_GPU_BLENDFACTOR_ONE_MINUS_DST_ALPHA;
    }
    return SDL_GPU_BLENDFACTOR_ONE;
}

SDL_GPUBlendOp blend_op(BlendOp o) {
    switch (o) {
        case BlendOp::add: return SDL_GPU_BLENDOP_ADD;
        case BlendOp::subtract: return SDL_GPU_BLENDOP_SUBTRACT;
        case BlendOp::reverse_subtract: return SDL_GPU_BLENDOP_REVERSE_SUBTRACT;
        case BlendOp::min: return SDL_GPU_BLENDOP_MIN;
        case BlendOp::max: return SDL_GPU_BLENDOP_MAX;
    }
    return SDL_GPU_BLENDOP_ADD;
}

SDL_GPUPrimitiveType primitive(Topology t) {
    switch (t) {
        case Topology::triangle_list: return SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        case Topology::triangle_strip: return SDL_GPU_PRIMITIVETYPE_TRIANGLESTRIP;
        case Topology::line_list: return SDL_GPU_PRIMITIVETYPE_LINELIST;
    }
    return SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
}

bool software_device(std::string_view name) {
    for (std::string_view s : {"llvmpipe", "lavapipe", "SwiftShader", "Microsoft Basic Render", "WARP"})
        if (name.contains(s)) return true;
    return false;
}

// SDL's video subsystem, while any device lives.
std::mutex video_mutex;
int        video_users = 0;

bool video_acquire(const std::string& driver) {
    std::scoped_lock lock(video_mutex);
    if (video_users == 0) {
        const bool choose = !driver.empty() && SDL_WasInit(SDL_INIT_VIDEO) == 0;
        if (choose) SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, driver.c_str(), SDL_HINT_OVERRIDE);
        const bool ok = SDL_InitSubSystem(SDL_INIT_VIDEO);
        if (choose) SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
        if (!ok) return false;
    }
    ++video_users;
    return true;
}

void video_release() {
    std::scoped_lock lock(video_mutex);
    if (--video_users == 0) SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

constexpr std::uint32_t staging_alignment = 512;  // D3D12's placement alignment, the strictest

std::uint32_t align_up(std::uint32_t v, std::uint32_t a) { return (v + a - 1) / a * a; }

// ── pipelines alike ─────────────────────────────────────────────────────

// What a pipeline is made of, written out: two descriptions that say the same give the same bytes. Labels are not of it.
template <class Value>
void say(std::string& into, const Value& value) {
    into.append(reinterpret_cast<const char*>(std::addressof(value)), sizeof value);
}

// The pipelines made, by what each is made of: two asked alike are one on the device, whoever asks, and one that nobody
// holds any more is kept for the next to ask, `kept_unheld` of them at most — so another scene or another shot of the
// same shaders and state makes none.
template <class Native>
class Alike {
public:
    struct One {
        Native*       native = nullptr;
        std::uint32_t held = 0;
    };
    using Entry = typename std::map<std::string, One>::iterator;
    static constexpr std::size_t kept_unheld = 256;

    [[nodiscard]] std::optional<Entry> take(const std::string& key) {
        const auto found = made_.find(key);
        if (found == made_.end()) return std::nullopt;
        if (found->second.held++ == 0) std::erase(unheld_, found);
        return found;
    }
    [[nodiscard]] Entry add(std::string key, Native* native) { return made_.try_emplace(std::move(key), One{native, 1}).first; }
    template <class Release>
    void leave(Entry one, const Release& release) {
        if (--one->second.held != 0) return;
        unheld_.push_back(one);
        if (unheld_.size() <= kept_unheld) return;
        release(unheld_.front()->second.native);
        made_.erase(unheld_.front());
        unheld_.erase(unheld_.begin());
    }
    template <class Release>
    void release_all(const Release& release) {
        for (auto& [key, one] : made_) release(one.native);
        made_.clear(), unheld_.clear();
    }

private:
    std::map<std::string, One> made_;
    std::vector<Entry>         unheld_;  // the longest unheld first
};

// ── the device ───────────────────────────────────────────────────────────

// The devices this module made and that live: `claim` takes only one of them (no RTTI to ask a Device's kind).
std::mutex made_mutex;
std::vector<const Device*> made_devices;

class SdlDevice final : public Device {
public:
    SdlDevice(SDL_GPUDevice* device, Caps caps) : device_(device), caps_(std::move(caps)) {
        {
            std::scoped_lock lock(made_mutex);
            made_devices.push_back(this);
        }
        // The order formats are preferred in for this backend.
        switch (caps_.backend) {
            case Backend::vulkan: preference_ = {ShaderFormat::spirv}; break;
            case Backend::metal: preference_ = {ShaderFormat::metallib, ShaderFormat::msl}; break;
            case Backend::d3d12: preference_ = {ShaderFormat::dxil, ShaderFormat::dxbc}; break;
            case Backend::webgpu:
            case Backend::webgl: break;  // never SDL's
        }
    }

    // The claimed window let go, on the window's thread.
    void release_window() {
        if (!window_) return;
        mlibs::trace::Span span("device.release_window", "rhi");  // the swapchain and the surface
        SDL_WaitForGPUIdle(device_);
        SDL_ReleaseWindowFromGPUDevice(device_, window_);
        window_ = nullptr;
    }
    // SDL's video is given back by whoever ends the device, on its own thread (end_async), not by the destructor.
    void keep_video() noexcept { keeps_video_ = true; }

    ~SdlDevice() override {
        SDL_WaitForGPUIdle(device_);
        release_window();
        for (auto& [id, fence] : fences_) SDL_ReleaseGPUFence(device_, fence);
        buffers_.for_each([&](Buffer, BufferSlot& b) { SDL_ReleaseGPUBuffer(device_, b.buffer); });
        textures_.for_each([&](Texture, TextureSlot& t) { SDL_ReleaseGPUTexture(device_, t.texture); });
        samplers_.for_each([&](Sampler, SDL_GPUSampler*& s) { SDL_ReleaseGPUSampler(device_, s); });
        graphics_made_.release_all([&](SDL_GPUGraphicsPipeline* p) { SDL_ReleaseGPUGraphicsPipeline(device_, p); });
        compute_made_.release_all([&](SDL_GPUComputePipeline* p) { SDL_ReleaseGPUComputePipeline(device_, p); });
        if (upload_) SDL_ReleaseGPUTransferBuffer(device_, upload_);
        if (download_) SDL_ReleaseGPUTransferBuffer(device_, download_);
        for (const Coming& one : coming_) SDL_ReleaseGPUFence(device_, one.fence), SDL_ReleaseGPUTransferBuffer(device_, one.room.buffer);
        for (const Room& one : rooms_) SDL_ReleaseGPUTransferBuffer(device_, one.buffer);
        {
            const std::scoped_lock loading(loader_mutex());
            SDL_DestroyGPUDevice(device_);
        }
        if (!keeps_video_) video_release();
        std::scoped_lock lock(made_mutex);
        std::erase(made_devices, static_cast<const Device*>(this));
    }

    const Caps& caps() const noexcept override { return caps_; }

    void destroy(Buffer b) noexcept override {
        if (auto* s = buffers_.get(b)) SDL_ReleaseGPUBuffer(device_, s->buffer), buffers_.erase(b);
    }
    void destroy(Texture t) noexcept override {
        if (auto* s = textures_.get(t)) SDL_ReleaseGPUTexture(device_, s->texture), textures_.erase(t);
    }
    void destroy(Sampler s) noexcept override {
        if (auto* p = samplers_.get(s)) SDL_ReleaseGPUSampler(device_, *p), samplers_.erase(s);
    }
    void destroy(GraphicsPipeline p) noexcept override {
        if (auto* s = graphics_.get(p)) graphics_made_.leave(s->made, [&](SDL_GPUGraphicsPipeline* one) { SDL_ReleaseGPUGraphicsPipeline(device_, one); }), graphics_.erase(p);
    }
    void destroy(ComputePipeline p) noexcept override {
        if (auto* s = compute_.get(p)) compute_made_.leave(s->made, [&](SDL_GPUComputePipeline* one) { SDL_ReleaseGPUComputePipeline(device_, one); }), compute_.erase(p);
    }

    std::size_t live() const noexcept override { return buffers_.size() + textures_.size() + samplers_.size() + graphics_.size() + compute_.size(); }

    std::optional<BufferDesc> describe(Buffer b) const noexcept override {
        const auto* s = buffers_.get(b);
        return s ? std::optional(s->desc) : std::nullopt;
    }
    std::optional<TextureDesc> describe(Texture t) const noexcept override {
        const auto* s = textures_.get(t);
        return s ? std::optional(s->desc) : std::nullopt;
    }
    bool exists(Sampler s) const noexcept override { return samplers_.contains(s); }
    std::optional<GraphicsPipelineInfo> describe(GraphicsPipeline p) const noexcept override {
        const auto* s = graphics_.get(p);
        return s ? std::optional(s->info) : std::nullopt;
    }
    std::optional<ComputePipelineInfo> describe(ComputePipeline p) const noexcept override {
        const auto* s = compute_.get(p);
        return s ? std::optional(s->info) : std::nullopt;
    }

    Result<void> wait(Submission s) override {
        auto it = std::ranges::find(fences_, s.id, &std::pair<std::uint64_t, SDL_GPUFence*>::first);
        if (it == fences_.end()) return {};  // already waited for
        const bool ok = SDL_WaitForGPUFences(device_, true, &it->second, 1);
        SDL_ReleaseGPUFence(device_, it->second);
        fences_.erase(it);
        if (!ok) return fail(Errc::device_lost, sdl_error("waiting for a submission"));
        return {};
    }

    Result<bool> finished(Submission s) override {
        const auto it = std::ranges::find(fences_, s.id, &std::pair<std::uint64_t, SDL_GPUFence*>::first);
        if (it == fences_.end()) return true;
        if (!SDL_QueryGPUFence(device_, it->second)) return false;
        SDL_ReleaseGPUFence(device_, it->second);
        fences_.erase(it);
        return true;
    }

    Result<void> wait_idle() override {
        const bool ok = SDL_WaitForGPUIdle(device_);
        for (auto& [id, fence] : fences_) SDL_ReleaseGPUFence(device_, fence);
        fences_.clear();
        if (!ok) return fail(Errc::device_lost, sdl_error("waiting for the device"));
        return {};
    }

protected:
    Result<Buffer> make(const BufferDesc& d) override {
        SDL_GPUBufferCreateInfo info{};
        info.usage = buffer_usage(d.usage);
        info.size = d.size;
        SDL_GPUBuffer* b = SDL_CreateGPUBuffer(device_, &info);
        if (!b) return fail(Errc::out_of_memory, sdl_error("creating a buffer"));
        if (!d.label.empty()) SDL_SetGPUBufferName(device_, b, std::string(d.label).c_str());
        return buffers_.insert({b, {d.size, d.usage, {}}});
    }

    Result<Texture> make(const TextureDesc& d) override {
        SDL_GPUTextureCreateInfo info{};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = texture_format(d.format);
        info.usage = texture_usage(d.usage);
        info.width = d.width;
        info.height = d.height;
        info.layer_count_or_depth = 1;
        info.num_levels = d.levels;
        info.sample_count = sample_count(d.samples);
        if (!SDL_GPUTextureSupportsFormat(device_, info.format, info.type, info.usage))
            return fail(Errc::unsupported, std::format("{} cannot make a {} texture for that use", caps_.device, name(d.format)));
        if (d.samples > 1 && !SDL_GPUTextureSupportsSampleCount(device_, info.format, info.sample_count))
            return fail(Errc::unsupported, std::format("{} cannot make a {} texture of {} samples", caps_.device, name(d.format), d.samples));
        SDL_GPUTexture* t = SDL_CreateGPUTexture(device_, &info);
        if (!t) return fail(Errc::out_of_memory, sdl_error("creating a texture"));
        if (!d.label.empty()) SDL_SetGPUTextureName(device_, t, std::string(d.label).c_str());
        return textures_.insert({t, {d.format, d.width, d.height, d.usage, {}, d.samples, d.levels}});
    }

    Result<Sampler> make(const SamplerDesc& d) override {
        SDL_GPUSamplerCreateInfo info{};
        info.min_filter = filter(d.min);
        info.mag_filter = filter(d.mag);
        info.mipmap_mode = d.between == Filter::linear ? SDL_GPU_SAMPLERMIPMAPMODE_LINEAR : SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
        info.address_mode_u = address(d.u);
        info.address_mode_v = address(d.v);
        info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        info.max_lod = 32;  // every level a texture has (one: its only level)
        SDL_GPUSampler* s = SDL_CreateGPUSampler(device_, &info);
        if (!s) return fail(Errc::backend, sdl_error("creating a sampler"));
        return samplers_.insert(s);
    }

    Result<GraphicsPipeline> make(const GraphicsPipelineDesc& d) override {
        if (d.more_targets.size() > max_more_targets || 1 + d.more_targets.size() > caps_.max_color_targets)
            return fail(Errc::unsupported, std::format("a pipeline of {} colour targets; the device has {} a pass", 1 + d.more_targets.size(), caps_.max_color_targets));
        const GraphicsPipelineInfo described_info = info_of(d);
        std::string key;
        if (auto said = say_shader(key, *d.vertex); !said) return std::unexpected(said.error());
        if (auto said = say_shader(key, *d.fragment); !said) return std::unexpected(said.error());
        say(key, d.vertex_buffers.size());
        for (const VertexBufferLayout& layout : d.vertex_buffers) {
            say(key, layout.stride), say(key, layout.per_instance), say(key, layout.attributes.size());
            for (const VertexAttribute& a : layout.attributes) say(key, a.location), say(key, a.format), say(key, a.offset);
        }
        const auto say_blend = [&](Format format, const Blend& blend) {
            say(key, format), say(key, blend.enabled), say(key, blend.src_color), say(key, blend.dst_color), say(key, blend.color_op);
            say(key, blend.src_alpha), say(key, blend.dst_alpha), say(key, blend.alpha_op);
        };
        say_blend(d.target, d.blend);
        say(key, d.more_targets.size());
        for (const MoreTarget& more : d.more_targets) say_blend(more.format, more.blend);
        say(key, d.topology), say(key, d.depth_target.has_value()), say(key, d.depth_target.value_or(Format{}));
        say(key, d.depth.test), say(key, d.depth.write), say(key, d.depth.compare), say(key, d.samples);
        if (const auto alike = graphics_made_.take(key)) return graphics_.insert({*alike, described_info});
        const mlibs::trace::Span span("device.pipeline", "rhi");  // one made: what is taken from those made is not
        auto vs = shader(*d.vertex);
        if (!vs) return std::unexpected(vs.error());
        auto fs = shader(*d.fragment);
        if (!fs) {
            SDL_ReleaseGPUShader(device_, *vs);
            return std::unexpected(fs.error());
        }
        std::vector<SDL_GPUVertexBufferDescription> buffers;
        std::vector<SDL_GPUVertexAttribute> attributes;
        for (std::size_t slot = 0; slot < d.vertex_buffers.size(); ++slot) {
            const VertexBufferLayout& l = d.vertex_buffers[slot];
            buffers.push_back({static_cast<Uint32>(slot), l.stride,
                               l.per_instance ? SDL_GPU_VERTEXINPUTRATE_INSTANCE : SDL_GPU_VERTEXINPUTRATE_VERTEX, 0});
            for (const VertexAttribute& a : l.attributes)
                attributes.push_back({a.location, static_cast<Uint32>(slot), vertex_format(a.format), a.offset});
        }
        auto described = [](Format format, const Blend& blend) {
            SDL_GPUColorTargetDescription one{};
            one.format = texture_format(format);
            one.blend_state.enable_blend = blend.enabled;
            one.blend_state.src_color_blendfactor = blend_factor(blend.src_color);
            one.blend_state.dst_color_blendfactor = blend_factor(blend.dst_color);
            one.blend_state.color_blend_op = blend_op(blend.color_op);
            one.blend_state.src_alpha_blendfactor = blend_factor(blend.src_alpha);
            one.blend_state.dst_alpha_blendfactor = blend_factor(blend.dst_alpha);
            one.blend_state.alpha_blend_op = blend_op(blend.alpha_op);
            return one;
        };
        std::array<SDL_GPUColorTargetDescription, max_color_targets> targets{};
        targets[0] = described(d.target, d.blend);
        for (std::uint32_t index = 0; index < described_info.more; ++index) targets[1 + index] = described(d.more_targets[index].format, d.more_targets[index].blend);

        SDL_GPUGraphicsPipelineCreateInfo info{};
        info.vertex_shader = *vs;
        info.fragment_shader = *fs;
        info.vertex_input_state.vertex_buffer_descriptions = buffers.data();
        info.vertex_input_state.num_vertex_buffers = static_cast<Uint32>(buffers.size());
        info.vertex_input_state.vertex_attributes = attributes.data();
        info.vertex_input_state.num_vertex_attributes = static_cast<Uint32>(attributes.size());
        info.primitive_type = primitive(d.topology);
        info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
        info.multisample_state.sample_count = sample_count(d.samples);
        info.target_info.color_target_descriptions = targets.data();
        info.target_info.num_color_targets = 1 + described_info.more;
        if (d.depth_target) {
            info.target_info.has_depth_stencil_target = true;
            info.target_info.depth_stencil_format = texture_format(*d.depth_target);
            info.depth_stencil_state.enable_depth_test = d.depth.test;
            info.depth_stencil_state.enable_depth_write = d.depth.write;
            info.depth_stencil_state.compare_op = compare_op(d.depth.compare);
        }
        SDL_GPUGraphicsPipeline* p = SDL_CreateGPUGraphicsPipeline(device_, &info);
        SDL_ReleaseGPUShader(device_, *vs);
        SDL_ReleaseGPUShader(device_, *fs);
        if (!p) return fail(Errc::backend, sdl_error(std::format("creating the pipeline {}", d.label.empty() ? d.fragment->entry : d.label)));
        return graphics_.insert({graphics_made_.add(std::move(key), p), described_info});
    }

    Result<ComputePipeline> make(const ComputePipelineDesc& d) override {
        const ShaderCode* code = pick(*d.shader);
        if (!code) return fail(Errc::unsupported, std::format("`{}` has no code this device takes", d.shader->entry));
        std::string key;
        if (auto said = say_shader(key, *d.shader); !said) return std::unexpected(said.error());
        if (const auto alike = compute_made_.take(key)) return compute_.insert({*alike, {counts(*d.shader)}});
        const mlibs::trace::Span span("device.pipeline", "rhi");
        const std::string entry(d.shader->entry);
        SDL_GPUComputePipelineCreateInfo info{};
        info.code_size = code->bytes.size();
        info.code = reinterpret_cast<const Uint8*>(code->bytes.data());
        info.entrypoint = entry.c_str();
        info.format = sdl_format(code->format);
        info.num_samplers = d.shader->samplers;
        info.num_readonly_storage_textures = d.shader->storage_textures;
        info.num_readonly_storage_buffers = d.shader->storage_buffers;
        info.num_readwrite_storage_textures = d.shader->rw_storage_textures;
        info.num_readwrite_storage_buffers = d.shader->rw_storage_buffers;
        info.num_uniform_buffers = d.shader->uniform_buffers;
        info.threadcount_x = d.shader->threads[0];
        info.threadcount_y = d.shader->threads[1];
        info.threadcount_z = d.shader->threads[2];
        SDL_GPUComputePipeline* p = SDL_CreateGPUComputePipeline(device_, &info);
        if (!p) return fail(Errc::backend, sdl_error(std::format("creating the compute pipeline {}", d.shader->entry)));
        return compute_.insert({compute_made_.add(std::move(key), p), {counts(*d.shader)}});
    }

    Result<Submission> run(const CommandList& list) override;
    Result<void> fetch(Texture t, Region region, std::span<std::byte> out) override;
    Result<void> fetch(Buffer b, std::uint32_t offset, std::span<std::byte> out) override;
    Result<Reading> begin_fetch(Texture t, Region region, std::uint32_t bytes) override;
    Result<bool> end_fetch(Reading r, std::span<std::byte> out) override;

public:
    // The window this device draws into: claimed, its swapchain in sync with
    // the display (or as fast as it goes).
    Result<void> claim(SDL_Window* window, bool vsync) {
        std::optional<mlibs::trace::Span> claiming{std::in_place, "device.claim", "rhi"};  // the surface and the swapchain
        if (!SDL_ClaimWindowForGPUDevice(device_, window)) {
            // A window of the offscreen video driver has no display: when the
            // backend makes no swapchain for it (no headless surface), the
            // device still draws, and present() shows nothing.
            const char* video = SDL_GetCurrentVideoDriver();
            if (video && std::string_view(video) == "offscreen") {
                displayless_ = true;
                return {};
            }
            return fail(Errc::unsupported, sdl_error("claiming the window for the GPU"));
        }
        window_ = window;
        claiming.reset();
        // The claim made the swapchain with SDL's own parameters, which are SDR and in step with the display: set again
        // only when they are not what is asked — setting them makes the swapchain anew (48 ms on an RTX 4080, X11).
        if (vsync || !SDL_WindowSupportsGPUPresentMode(device_, window, SDL_GPU_PRESENTMODE_IMMEDIATE)) return {};
        mlibs::trace::Span parameters("device.swapchain", "rhi");
        if (!SDL_SetGPUSwapchainParameters(device_, window, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, SDL_GPU_PRESENTMODE_IMMEDIATE))
            return fail(Errc::unsupported, sdl_error("setting the window's swapchain"));
        return {};
    }

protected:
    // The frame blitted into the next swapchain texture (SDL converts to the
    // swapchain's format and scales to its size), after every submission so
    // far, since command buffers run in order.
    Result<bool> show(Texture frame) override {
        if (displayless_) return false;  // an offscreen window: nothing to show
        if (!window_) return fail(Errc::unsupported, "present: the device was made for no window (mrender::rhi::sdl::Options::window)");
        const TextureSlot* f = textures_.get(frame);
        if (!f) return fail(Errc::invalid, "present: a stale texture handle");
        SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(device_);
        if (!cmd) return fail(Errc::device_lost, sdl_error("acquiring a command buffer"));
        SDL_GPUTexture* swap = nullptr;
        Uint32 w = 0, h = 0;
        if (!SDL_WaitAndAcquireGPUSwapchainTexture(cmd, window_, &swap, &w, &h)) {
            SDL_CancelGPUCommandBuffer(cmd);
            return fail(Errc::device_lost, sdl_error("acquiring the window's swapchain texture"));
        }
        if (swap && w > 0 && h > 0) {
            SDL_GPUBlitInfo blit{};
            blit.source.texture = f->texture;
            blit.source.w = f->desc.width;
            blit.source.h = f->desc.height;
            blit.destination.texture = swap;
            blit.destination.w = w;
            blit.destination.h = h;
            blit.load_op = SDL_GPU_LOADOP_DONT_CARE;
            blit.filter = (w == f->desc.width && h == f->desc.height) ? SDL_GPU_FILTER_NEAREST : SDL_GPU_FILTER_LINEAR;
            SDL_BlitGPUTexture(cmd, &blit);
        }
        if (!SDL_SubmitGPUCommandBuffer(cmd)) return fail(Errc::device_lost, sdl_error("submitting the present"));
        return swap != nullptr;
    }

private:
    SDL_Window* window_ = nullptr;  // claimed (Options::window)
    bool        displayless_ = false;  // made for an offscreen window it could not claim
    bool        keeps_video_ = false;  // SDL's video is its ender's to give back

    struct BufferSlot {
        SDL_GPUBuffer* buffer = nullptr;
        BufferDesc     desc;
    };
    struct TextureSlot {
        SDL_GPUTexture* texture = nullptr;
        TextureDesc     desc;
    };
    struct GraphicsSlot {
        Alike<SDL_GPUGraphicsPipeline>::Entry made;  // shared with every handle of a pipeline alike
        GraphicsPipelineInfo                  info;
    };
    struct ComputeSlot {
        Alike<SDL_GPUComputePipeline>::Entry made;
        ComputePipelineInfo                  info;
    };

    // The code of the format this backend prefers among a shader's.
    const ShaderCode* pick(const ShaderDesc& d) const {
        for (ShaderFormat f : preference_)
            if (caps_.formats.has(f))
                if (const ShaderCode* c = d.code_for(f)) return c;
        return nullptr;
    }

    // A shader as a pipeline's key has it: what the device is given of it, and its code by the number that code has here
    // (the same bytes, the same number).
    Result<void> say_shader(std::string& into, const ShaderDesc& d) {
        const ShaderCode* code = pick(d);
        if (!code) return fail(Errc::unsupported, std::format("`{}` has no code this device takes", d.entry));
        const std::string_view bytes(reinterpret_cast<const char*>(code->bytes.data()), code->bytes.size());
        auto found = codes_.find(bytes);
        if (found == codes_.end()) found = codes_.emplace(std::string(bytes), static_cast<std::uint32_t>(codes_.size())).first;
        say(into, found->second), say(into, code->format), say(into, d.stage), say(into, d.entry.size()), into.append(d.entry);
        say(into, d.samplers), say(into, d.storage_textures), say(into, d.storage_buffers), say(into, d.uniform_buffers);
        say(into, d.rw_storage_textures), say(into, d.rw_storage_buffers), say(into, d.threads);
        return {};
    }

    Result<SDL_GPUShader*> shader(const ShaderDesc& d) {
        const ShaderCode* code = pick(d);
        if (!code) return fail(Errc::unsupported, std::format("`{}` has no code this device takes", d.entry));
        const std::string entry(d.entry);
        SDL_GPUShaderCreateInfo info{};
        info.code_size = code->bytes.size();
        info.code = reinterpret_cast<const Uint8*>(code->bytes.data());
        info.entrypoint = entry.c_str();
        info.format = sdl_format(code->format);
        info.stage = d.stage == Stage::vertex ? SDL_GPU_SHADERSTAGE_VERTEX : SDL_GPU_SHADERSTAGE_FRAGMENT;
        info.num_samplers = d.samplers;
        info.num_storage_textures = d.storage_textures;
        info.num_storage_buffers = d.storage_buffers;
        info.num_uniform_buffers = d.uniform_buffers;
        SDL_GPUShader* s = SDL_CreateGPUShader(device_, &info);
        if (!s) return fail(Errc::backend, sdl_error(std::format("creating the shader `{}` ({})", d.entry, name(code->format))));
        return s;
    }

    // A transfer buffer of at least `size` bytes (kept, grown by doubling).
    SDL_GPUTransferBuffer* transfer(SDL_GPUTransferBuffer*& tb, std::uint32_t& capacity, std::uint32_t size, SDL_GPUTransferBufferUsage usage) {
        if (tb && capacity >= size) return tb;
        if (tb) SDL_ReleaseGPUTransferBuffer(device_, tb);
        capacity = std::max(size, capacity * 2);
        SDL_GPUTransferBufferCreateInfo info{};
        info.usage = usage;
        info.size = capacity;
        tb = SDL_CreateGPUTransferBuffer(device_, &info);
        if (!tb) capacity = 0;
        return tb;
    }

    // A texture's region copied into a download buffer, on `cmd`.
    void download(SDL_GPUCommandBuffer* cmd, Texture t, Region region, SDL_GPUTransferBuffer* into) {
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
        SDL_GPUTextureRegion from{};
        from.texture = textures_.get(t)->texture;
        from.x = region.x, from.y = region.y, from.w = region.width, from.h = region.height, from.d = 1;
        SDL_GPUTextureTransferInfo to{};
        to.transfer_buffer = into;
        to.pixels_per_row = region.width;
        to.rows_per_layer = region.height;
        SDL_DownloadFromGPUTexture(copy, &from, &to);
        SDL_EndGPUCopyPass(copy);
    }
    Result<void> taken(SDL_GPUTransferBuffer* from, std::span<std::byte> out) {
        const auto* mapped = static_cast<const std::byte*>(SDL_MapGPUTransferBuffer(device_, from, false));
        if (!mapped) return fail(Errc::backend, sdl_error("mapping the download buffer"));
        std::memcpy(out.data(), mapped, out.size());
        SDL_UnmapGPUTransferBuffer(device_, from);
        return {};
    }

    Result<void> finish(SDL_GPUCommandBuffer* cmd) {
        SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
        if (!fence) return fail(Errc::device_lost, sdl_error("submitting"));
        const bool ok = SDL_WaitForGPUFences(device_, true, &fence, 1);
        SDL_ReleaseGPUFence(device_, fence);
        if (!ok) return fail(Errc::device_lost, sdl_error("waiting for a readback"));
        return {};
    }

    SDL_GPUDevice*                                    device_;
    Caps                                              caps_;
    std::vector<ShaderFormat>                         preference_;
    mlibs::memory::SlotMap<BufferSlot, BufferTag>                    buffers_;
    mlibs::memory::SlotMap<TextureSlot, TextureTag>                  textures_;
    mlibs::memory::SlotMap<SDL_GPUSampler*, SamplerTag>              samplers_;
    mlibs::memory::SlotMap<GraphicsSlot, GraphicsPipelineTag>        graphics_;
    mlibs::memory::SlotMap<ComputeSlot, ComputePipelineTag>          compute_;
    // The native pipelines the handles above are of, each made once for all alike.
    Alike<SDL_GPUGraphicsPipeline>                                   graphics_made_;
    Alike<SDL_GPUComputePipeline>                                    compute_made_;
    std::map<std::string, std::uint32_t, std::less<>>                codes_;  // every shader code seen, numbered
    // A picture being read back, in a download buffer of its own; and the buffers of those read, for the next.
    struct Room {
        SDL_GPUTransferBuffer* buffer = nullptr;
        std::uint32_t          size = 0;
    };
    struct Coming {
        std::uint64_t id = 0;
        SDL_GPUFence* fence = nullptr;
        Room          room;
        std::uint32_t bytes = 0;
    };
    std::vector<Coming> coming_;
    std::vector<Room>   rooms_;
    std::uint64_t       next_reading_ = 1;
    // The submissions not yet known to be done, a few at most: kept in a row whose room stays, so a frame's submission
    // allocates nothing here.
    std::vector<std::pair<std::uint64_t, SDL_GPUFence*>> fences_;
    std::uint64_t                                     next_submission_ = 1;
    SDL_GPUTransferBuffer*                            upload_ = nullptr;
    std::uint32_t                                     upload_capacity_ = 0;
    SDL_GPUTransferBuffer*                            download_ = nullptr;
    std::uint32_t                                     download_capacity_ = 0;
    std::vector<std::uint32_t>                        staged_;  // per upload command, its offset in upload_
};

Result<Submission> SdlDevice::run(const CommandList& list) {
    const mlibs::trace::Span span("device.submit", "rhi");
    const auto commands = list.commands();

    // Every upload's bytes, staged in one mapping of the upload buffer.
    staged_.clear();
    std::uint32_t total = 0;
    for (const Command& c : commands) {
        std::uint32_t size = 0;
        if (const auto* u = std::get_if<cmd::UploadBuffer>(&c)) size = static_cast<std::uint32_t>(u->data.size());
        if (const auto* u = std::get_if<cmd::UploadTexture>(&c)) {
            const Format format = textures_.get(u->texture)->desc.format;
            size = static_cast<std::uint32_t>(row_bytes(format, u->region.width) * rows_of(format, u->region.height));
        }
        if (size) {
            total = align_up(total, staging_alignment);
            staged_.push_back(total);
            total += size;
        }
    }
    if (total) {
        // Never smaller than 8 MiB: making the buffer again larger costs milliseconds (measured on an
        // RTX 4080: some 14 ms for 16 MiB), which a frame in the middle of a run has not got; a frame's
        // usual uploads fit the first one.
        if (!transfer(upload_, upload_capacity_, std::max<std::uint32_t>(total, 8u << 20), SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD))
            return fail(Errc::out_of_memory, sdl_error("creating the upload buffer"));
        auto* mapped = static_cast<std::byte*>(SDL_MapGPUTransferBuffer(device_, upload_, true));
        if (!mapped) return fail(Errc::backend, sdl_error("mapping the upload buffer"));
        std::size_t n = 0;
        for (const Command& c : commands) {
            if (const auto* u = std::get_if<cmd::UploadBuffer>(&c)) {
                std::memcpy(mapped + staged_[n++], u->data.data(), u->data.size());
            } else if (const auto* t = std::get_if<cmd::UploadTexture>(&c)) {
                // Rows packed tightly, whatever their pitch in the list.
                const Format format = textures_.get(t->texture)->desc.format;
                const std::size_t row = row_bytes(format, t->region.width);
                const std::size_t pitch = t->row_bytes ? t->row_bytes : row;
                for (std::uint32_t y = 0; y < rows_of(format, t->region.height); ++y)
                    std::memcpy(mapped + staged_[n] + y * row, t->data.data() + y * pitch, row);
                ++n;
            }
        }
        SDL_UnmapGPUTransferBuffer(device_, upload_);
    }

    SDL_GPUCommandBuffer* cb = SDL_AcquireGPUCommandBuffer(device_);
    if (!cb) return fail(Errc::device_lost, sdl_error("acquiring a command buffer"));
    SDL_GPUCopyPass*    copy = nullptr;
    SDL_GPURenderPass*  render = nullptr;
    SDL_GPUComputePass* compute = nullptr;
    std::size_t         upload_index = 0;
    std::string         failure;
    auto copy_pass = [&] {
        if (!copy) copy = SDL_BeginGPUCopyPass(cb);
        return copy;
    };
    auto end_copy = [&] {
        if (copy) SDL_EndGPUCopyPass(copy), copy = nullptr;
    };

    for (const Command& c : commands) {
        std::visit(
            [&]<class T>(const T& x) {
                if constexpr (std::is_same_v<T, cmd::UploadBuffer>) {
                    const SDL_GPUTransferBufferLocation from{upload_, staged_[upload_index++]};
                    const SDL_GPUBufferRegion to{buffers_.get(x.buffer)->buffer, x.offset, static_cast<Uint32>(x.data.size())};
                    if (auto* p = copy_pass()) SDL_UploadToGPUBuffer(p, &from, &to, false);
                } else if constexpr (std::is_same_v<T, cmd::UploadTexture>) {
                    SDL_GPUTextureTransferInfo from{};
                    from.transfer_buffer = upload_;
                    from.offset = staged_[upload_index++];
                    from.pixels_per_row = x.region.width;
                    from.rows_per_layer = x.region.height;
                    SDL_GPUTextureRegion to{};
                    to.texture = textures_.get(x.texture)->texture;
                    to.mip_level = x.level;
                    to.x = x.region.x, to.y = x.region.y, to.w = x.region.width, to.h = x.region.height, to.d = 1;
                    if (auto* p = copy_pass()) SDL_UploadToGPUTexture(p, &from, &to, false);
                } else if constexpr (std::is_same_v<T, cmd::CopyTexture>) {
                    SDL_GPUTextureLocation from{}, to{};
                    from.texture = textures_.get(x.from)->texture;
                    from.x = x.region.x, from.y = x.region.y;
                    to.texture = textures_.get(x.to)->texture;
                    to.x = x.x, to.y = x.y;
                    if (auto* p = copy_pass()) SDL_CopyGPUTextureToTexture(p, &from, &to, x.region.width, x.region.height, 1, false);
                } else if constexpr (std::is_same_v<T, cmd::BeginRender>) {
                    end_copy();
                    std::array<SDL_GPUColorTargetInfo, max_color_targets> targets{};
                    Uint32                                                count = 0;
                    auto colour = [&](const ColorTarget& one) {
                        SDL_GPUColorTargetInfo& target = targets[count++];
                        target.texture = textures_.get(one.texture)->texture;
                        target.clear_color = {one.clear[0], one.clear[1], one.clear[2], one.clear[3]};
                        target.load_op = one.load == LoadOp::clear  ? SDL_GPU_LOADOP_CLEAR
                                         : one.load == LoadOp::load ? SDL_GPU_LOADOP_LOAD
                                                                    : SDL_GPU_LOADOP_DONT_CARE;
                        target.store_op = SDL_GPU_STOREOP_STORE;
                        if (one.resolve) {
                            target.resolve_texture = textures_.get(one.resolve)->texture;
                            target.store_op = SDL_GPU_STOREOP_RESOLVE;
                        }
                    };
                    colour(x.target);
                    for (const ColorTarget& another : x.more)
                        if (another.texture) colour(another);
                    SDL_GPUDepthStencilTargetInfo depth{};
                    if (x.depth.texture) {
                        depth.texture = textures_.get(x.depth.texture)->texture;
                        depth.clear_depth = x.depth.clear_depth;
                        depth.load_op = load_op(x.depth.load);
                        depth.store_op = x.depth.store ? SDL_GPU_STOREOP_STORE : SDL_GPU_STOREOP_DONT_CARE;
                        depth.stencil_load_op = load_op(x.depth.load);
                        depth.stencil_store_op = x.depth.store ? SDL_GPU_STOREOP_STORE : SDL_GPU_STOREOP_DONT_CARE;
                        depth.clear_stencil = x.depth.clear_stencil;
                    }
                    render = SDL_BeginGPURenderPass(cb, targets.data(), count, x.depth.texture ? &depth : nullptr);
                    if (!render) failure = sdl_error("beginning a render pass");
                } else if constexpr (std::is_same_v<T, cmd::EndRender>) {
                    if (render) SDL_EndGPURenderPass(render), render = nullptr;
                } else if constexpr (std::is_same_v<T, cmd::SetPipeline>) {
                    if (render) SDL_BindGPUGraphicsPipeline(render, graphics_.get(x.pipeline)->made->second.native);
                } else if constexpr (std::is_same_v<T, cmd::SetViewport>) {
                    const SDL_GPUViewport v{x.x, x.y, x.width, x.height, 0, 1};
                    if (render) SDL_SetGPUViewport(render, &v);
                } else if constexpr (std::is_same_v<T, cmd::SetScissor>) {
                    const SDL_Rect r{static_cast<int>(x.rect.x), static_cast<int>(x.rect.y), static_cast<int>(x.rect.width),
                                     static_cast<int>(x.rect.height)};
                    if (render) SDL_SetGPUScissor(render, &r);
                } else if constexpr (std::is_same_v<T, cmd::BindVertexBuffer>) {
                    const SDL_GPUBufferBinding b{buffers_.get(x.buffer)->buffer, x.offset};
                    if (render) SDL_BindGPUVertexBuffers(render, x.slot, &b, 1);
                } else if constexpr (std::is_same_v<T, cmd::BindIndexBuffer>) {
                    const SDL_GPUBufferBinding b{buffers_.get(x.buffer)->buffer, x.offset};
                    if (render) SDL_BindGPUIndexBuffer(render, &b, x.wide ? SDL_GPU_INDEXELEMENTSIZE_32BIT : SDL_GPU_INDEXELEMENTSIZE_16BIT);
                } else if constexpr (std::is_same_v<T, cmd::BindTexture>) {
                    const SDL_GPUTextureSamplerBinding b{textures_.get(x.texture)->texture, *samplers_.get(x.sampler)};
                    if (x.stage == Stage::vertex && render) SDL_BindGPUVertexSamplers(render, x.slot, &b, 1);
                    if (x.stage == Stage::fragment && render) SDL_BindGPUFragmentSamplers(render, x.slot, &b, 1);
                    if (x.stage == Stage::compute && compute) SDL_BindGPUComputeSamplers(compute, x.slot, &b, 1);
                } else if constexpr (std::is_same_v<T, cmd::BindStorageTexture>) {
                    SDL_GPUTexture* t = textures_.get(x.texture)->texture;
                    if (x.stage == Stage::vertex && render) SDL_BindGPUVertexStorageTextures(render, x.slot, &t, 1);
                    if (x.stage == Stage::fragment && render) SDL_BindGPUFragmentStorageTextures(render, x.slot, &t, 1);
                    if (x.stage == Stage::compute && compute) SDL_BindGPUComputeStorageTextures(compute, x.slot, &t, 1);
                } else if constexpr (std::is_same_v<T, cmd::BindStorageBuffer>) {
                    SDL_GPUBuffer* b = buffers_.get(x.buffer)->buffer;
                    if (x.stage == Stage::vertex && render) SDL_BindGPUVertexStorageBuffers(render, x.slot, &b, 1);
                    if (x.stage == Stage::fragment && render) SDL_BindGPUFragmentStorageBuffers(render, x.slot, &b, 1);
                    if (x.stage == Stage::compute && compute) SDL_BindGPUComputeStorageBuffers(compute, x.slot, &b, 1);
                } else if constexpr (std::is_same_v<T, cmd::Draw>) {
                    if (render) SDL_DrawGPUPrimitives(render, x.vertices, x.instances, x.first_vertex, x.first_instance);
                } else if constexpr (std::is_same_v<T, cmd::DrawIndexed>) {
                    if (render) SDL_DrawGPUIndexedPrimitives(render, x.indices, x.instances, x.first_index, x.vertex_offset, x.first_instance);
                } else if constexpr (std::is_same_v<T, cmd::BeginCompute>) {
                    end_copy();
                    std::vector<SDL_GPUStorageTextureReadWriteBinding> textures;
                    for (Texture t : x.textures) {
                        SDL_GPUStorageTextureReadWriteBinding b{};
                        b.texture = textures_.get(t)->texture;
                        textures.push_back(b);
                    }
                    std::vector<SDL_GPUStorageBufferReadWriteBinding> buffers;
                    for (Buffer b : x.buffers) {
                        SDL_GPUStorageBufferReadWriteBinding s{};
                        s.buffer = buffers_.get(b)->buffer;
                        buffers.push_back(s);
                    }
                    compute = SDL_BeginGPUComputePass(cb, textures.data(), static_cast<Uint32>(textures.size()), buffers.data(),
                                                      static_cast<Uint32>(buffers.size()));
                    if (!compute) failure = sdl_error("beginning a compute pass");
                } else if constexpr (std::is_same_v<T, cmd::EndCompute>) {
                    if (compute) SDL_EndGPUComputePass(compute), compute = nullptr;
                } else if constexpr (std::is_same_v<T, cmd::SetComputePipeline>) {
                    if (compute) SDL_BindGPUComputePipeline(compute, compute_.get(x.pipeline)->made->second.native);
                } else if constexpr (std::is_same_v<T, cmd::Dispatch>) {
                    if (compute) SDL_DispatchGPUCompute(compute, x.x, x.y, x.z);
                } else if constexpr (std::is_same_v<T, cmd::PushUniforms>) {
                    const auto len = static_cast<Uint32>(x.data.size());
                    if (x.stage == Stage::vertex) SDL_PushGPUVertexUniformData(cb, x.slot, x.data.data(), len);
                    if (x.stage == Stage::fragment) SDL_PushGPUFragmentUniformData(cb, x.slot, x.data.data(), len);
                    if (x.stage == Stage::compute) SDL_PushGPUComputeUniformData(cb, x.slot, x.data.data(), len);
                }
            },
            c);
        if (!failure.empty()) break;
    }
    end_copy();
    if (render) SDL_EndGPURenderPass(render);
    if (compute) SDL_EndGPUComputePass(compute);
    if (!failure.empty()) {
        SDL_CancelGPUCommandBuffer(cb);
        return fail(Errc::backend, failure);
    }
    SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cb);
    if (!fence) return fail(Errc::device_lost, sdl_error("submitting"));
    // Those the device is done with are let go, the oldest first: who never waits for them keeps none.
    const auto going = std::ranges::find_if(fences_, [&](const auto& one) { return !SDL_QueryGPUFence(device_, one.second); });
    for (auto done = fences_.begin(); done != going; ++done) SDL_ReleaseGPUFence(device_, done->second);
    fences_.erase(fences_.begin(), going);
    const Submission s{next_submission_++};
    fences_.emplace_back(s.id, fence);
    return s;
}

Result<void> SdlDevice::fetch(Texture t, Region region, std::span<std::byte> out) {
    const auto size = static_cast<std::uint32_t>(out.size());
    if (!transfer(download_, download_capacity_, size, SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD))
        return fail(Errc::out_of_memory, sdl_error("creating the download buffer"));
    SDL_GPUCommandBuffer* cb = SDL_AcquireGPUCommandBuffer(device_);
    if (!cb) return fail(Errc::device_lost, sdl_error("acquiring a command buffer"));
    download(cb, t, region, download_);
    if (auto r = finish(cb); !r) return r;
    return taken(download_, out);
}

Result<Reading> SdlDevice::begin_fetch(Texture t, Region region, std::uint32_t bytes) {
    // The least room of those that hold it; none: one of its size.
    Room room;
    auto fits = rooms_.end();
    for (auto one = rooms_.begin(); one != rooms_.end(); ++one)
        if (one->size >= bytes && (fits == rooms_.end() || one->size < fits->size)) fits = one;
    if (fits != rooms_.end()) {
        room = *fits;
        rooms_.erase(fits);
    } else {
        const SDL_GPUTransferBufferCreateInfo info{.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, .size = bytes, .props = 0};
        room = {SDL_CreateGPUTransferBuffer(device_, &info), bytes};
        if (!room.buffer) return fail(Errc::out_of_memory, sdl_error("creating a download buffer"));
    }
    SDL_GPUCommandBuffer* cb = SDL_AcquireGPUCommandBuffer(device_);
    SDL_GPUFence* fence = nullptr;
    if (cb) {
        download(cb, t, region, room.buffer);
        fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cb);
    }
    if (!fence) {
        rooms_.push_back(room);
        return fail(Errc::device_lost, sdl_error("asking for a readback"));
    }
    coming_.push_back({next_reading_, fence, room, bytes});
    return Reading{next_reading_++};
}

Result<bool> SdlDevice::end_fetch(Reading r, std::span<std::byte> out) {
    const auto one = std::ranges::find(coming_, r.id, &Coming::id);
    if (one == coming_.end()) return fail(Errc::invalid, "read: a reading that is over, or was not begun");
    if (out.size() != one->bytes) return fail(Errc::invalid, std::format("read: {} bytes asked of a reading of {}", out.size(), one->bytes));
    if (!SDL_QueryGPUFence(device_, one->fence)) return false;
    const auto read = taken(one->room.buffer, out);
    SDL_ReleaseGPUFence(device_, one->fence);
    rooms_.push_back(one->room);
    coming_.erase(one);
    if (!read) return std::unexpected(read.error());
    return true;
}

Result<void> SdlDevice::fetch(Buffer b, std::uint32_t offset, std::span<std::byte> out) {
    const auto size = static_cast<std::uint32_t>(out.size());
    if (!transfer(download_, download_capacity_, size, SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD))
        return fail(Errc::out_of_memory, sdl_error("creating the download buffer"));
    SDL_GPUCommandBuffer* cb = SDL_AcquireGPUCommandBuffer(device_);
    if (!cb) return fail(Errc::device_lost, sdl_error("acquiring a command buffer"));
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cb);
    const SDL_GPUBufferRegion from{buffers_.get(b)->buffer, offset, size};
    const SDL_GPUTransferBufferLocation to{download_, 0};
    SDL_DownloadFromGPUBuffer(copy, &from, &to);
    SDL_EndGPUCopyPass(copy);
    if (auto r = finish(cb); !r) return r;
    return taken(download_, out);
}

}  // namespace

namespace {

// The device, SDL's video held for it already (released here when none is made: `release_video`).
Result<std::unique_ptr<SdlDevice>> make(const Options& options, bool release_video) {
    const SDL_PropertiesID props = SDL_CreateProperties();
    auto want = [&](const char* key, ShaderFormat f) { SDL_SetBooleanProperty(props, key, options.formats.has(f)); };
    want(SDL_PROP_GPU_DEVICE_CREATE_SHADERS_SPIRV_BOOLEAN, ShaderFormat::spirv);
    want(SDL_PROP_GPU_DEVICE_CREATE_SHADERS_MSL_BOOLEAN, ShaderFormat::msl);
    want(SDL_PROP_GPU_DEVICE_CREATE_SHADERS_METALLIB_BOOLEAN, ShaderFormat::metallib);
    want(SDL_PROP_GPU_DEVICE_CREATE_SHADERS_DXBC_BOOLEAN, ShaderFormat::dxbc);
    want(SDL_PROP_GPU_DEVICE_CREATE_SHADERS_DXIL_BOOLEAN, ShaderFormat::dxil);
    SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_DEBUGMODE_BOOLEAN, options.debug);
    SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_PREFERLOWPOWER_BOOLEAN, options.prefer_low_power);
    if (options.backend) SDL_SetStringProperty(props, SDL_PROP_GPU_DEVICE_CREATE_NAME_STRING, driver_of(*options.backend));
    SDL_GPUDevice* device = nullptr;
    {
        const std::scoped_lock loading(loader_mutex());
        device = SDL_CreateGPUDeviceWithProperties(props);
    }
    SDL_DestroyProperties(props);
    if (!device) {
        std::string why = sdl_error("no GPU device");
        if (release_video) video_release();
        return fail(Errc::unsupported, std::move(why));
    }
    const char* driver = SDL_GetGPUDeviceDriver(device);
    const auto backend = backend_of(driver ? driver : "");
    if (!backend) {
        {
            const std::scoped_lock loading(loader_mutex());
            SDL_DestroyGPUDevice(device);
        }
        if (release_video) video_release();
        return fail(Errc::unsupported, std::format("SDL chose the GPU driver `{}`, which rhi does not map", driver ? driver : "?"));
    }
    Caps caps;
    caps.backend = *backend;
    const SDL_PropertiesID info = SDL_GetGPUDeviceProperties(device);
    const char* device_name = info ? SDL_GetStringProperty(info, SDL_PROP_GPU_DEVICE_NAME_STRING, nullptr) : nullptr;
    caps.device = device_name ? device_name : std::string(name(*backend));
    caps.formats = ours(SDL_GetGPUShaderFormats(device)) & options.formats;
    caps.software = software_device(caps.device);
    caps.subpixel_bits = subpixel_bits_of(caps.device);  // SwiftShader's Vulkan keeps 4, as its WebGPU does
    caps.compute = true;
    caps.max_texture_size = 8192;
    caps.max_color_targets = max_color_targets;  // every backend of SDL_GPU has four and more a pass
    for (const auto& [n, count] : {std::pair{8u, SDL_GPU_SAMPLECOUNT_8}, std::pair{4u, SDL_GPU_SAMPLECOUNT_4}, std::pair{2u, SDL_GPU_SAMPLECOUNT_2}})
        if (SDL_GPUTextureSupportsSampleCount(device, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, count)) {
            caps.max_samples = n;
            break;
        }
    caps.depth = SDL_GPUTextureSupportsFormat(device, SDL_GPU_TEXTUREFORMAT_D32_FLOAT, SDL_GPU_TEXTURETYPE_2D,
                                              SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET) &&
                 SDL_GPUTextureSupportsFormat(device, SDL_GPU_TEXTUREFORMAT_D32_FLOAT_S8_UINT, SDL_GPU_TEXTURETYPE_2D,
                                              SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET);
    // Blocks: both of a kind's codings, sampled.
    const auto sampled = [device](SDL_GPUTextureFormat plain, SDL_GPUTextureFormat colours) {
        return SDL_GPUTextureSupportsFormat(device, plain, SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREUSAGE_SAMPLER) &&
               SDL_GPUTextureSupportsFormat(device, colours, SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREUSAGE_SAMPLER);
    };
    caps.bc7 = sampled(SDL_GPU_TEXTUREFORMAT_BC7_RGBA_UNORM, SDL_GPU_TEXTUREFORMAT_BC7_RGBA_UNORM_SRGB);
    caps.astc = sampled(SDL_GPU_TEXTUREFORMAT_ASTC_4x4_UNORM, SDL_GPU_TEXTUREFORMAT_ASTC_4x4_UNORM_SRGB);
    caps.etc2 = false;  // SDL_GPU names no ETC2 format
    return std::make_unique<SdlDevice>(device, std::move(caps));
}

}  // namespace

// Options::hardware_only, before the first Vulkan instance: the loader told which drivers to load, once, unless the
// environment has chosen already. Set on the thread that starts the making, before its thread exists.
void choose_vulkan_drivers(const Options& options) {
    if constexpr (!mcpplibs::os::is_linux) return;
    static bool chosen = false;
    if (!options.hardware_only || chosen) return;
    chosen = true;
    for (const char* variable : {"VK_LOADER_DRIVERS_SELECT", "VK_LOADER_DRIVERS_DISABLE", "VK_DRIVER_FILES", "VK_ICD_FILENAMES"})
        if (mcpplibs::os::env::get(variable)) return;
    const std::vector<std::uint32_t> vendors = display_vendors();
    const VulkanDriverChoice choice = vulkan_driver_choice(vendors);
    (void)SDL_setenv_unsafe(choice.variable.c_str(), choice.globs.c_str(), 1);
    if (mcpplibs::os::env::get("VK_ADD_DRIVER_FILES") || !std::ranges::contains(vendors, std::uint32_t{0x10de})) return;
    if (const auto linked = linked_driver()) (void)SDL_setenv_unsafe("VK_ADD_DRIVER_FILES", mcpplibs::os::fs::utf8(*linked).c_str(), 1);
}

Result<std::unique_ptr<Device>> create(const Options& options) {
    if (options.formats.empty()) return fail(Errc::invalid, "no shader format: say which formats the program's shaders carry");
    choose_vulkan_drivers(options);
    if (!options.vulkan_library.empty()) SDL_SetHint(SDL_HINT_VULKAN_LIBRARY, options.vulkan_library.c_str());
    if (!video_acquire(options.video_driver)) return fail(Errc::unsupported, sdl_error("initialising SDL's video subsystem"));
    auto made = make(options, true);
    if (!made) return std::unexpected(made.error());
    if (options.window != 0) {
        if (auto r = claim(**made, options.window, options.vsync); !r) return std::unexpected(r.error());
    }
    return std::unique_ptr<Device>(std::move(*made));
}

Making::Making(Making&& other) noexcept : made_(std::move(other.made_)), video_held_(std::exchange(other.video_held_, false)) {}
Making& Making::operator=(Making&& other) noexcept {
    if (this != &other) {
        if (made_.valid()) (void)get();  // the one held before goes first
        made_ = std::move(other.made_);
        video_held_ = std::exchange(other.video_held_, false);
    }
    return *this;
}
Making::~Making() {
    if (made_.valid()) (void)get();  // a device made and not taken goes now (on this thread)
}
bool Making::valid() const noexcept { return made_.valid(); }
bool Making::ready() const { return made_.valid() && made_.wait_for(std::chrono::seconds(0)) == std::future_status::ready; }

Result<std::unique_ptr<Device>> Making::get() {
    if (!made_.valid()) return fail(Errc::invalid, "the device was taken already (Making::get once)");
    auto made = made_.get();
    if (!made && std::exchange(video_held_, false)) video_release();  // on the thread that brought it up
    if (made) video_held_ = false;                                     // the device's now: it releases it
    return made;
}

Making create_async(const Options& options, std::function<void(Device*)> made) {
    Making making;
    if (options.formats.empty()) {
        std::promise<Result<std::unique_ptr<Device>>> none;
        none.set_value(fail(Errc::invalid, "no shader format: say which formats the program's shaders carry"));
        making.made_ = none.get_future();
        if (made) made(nullptr);  // no thread: at once, here
        return making;
    }
    if (!options.vulkan_library.empty()) SDL_SetHint(SDL_HINT_VULKAN_LIBRARY, options.vulkan_library.c_str());
    choose_vulkan_drivers(options);
    if (!video_acquire(options.video_driver)) {
        std::promise<Result<std::unique_ptr<Device>>> none;
        none.set_value(fail(Errc::unsupported, sdl_error("initialising SDL's video subsystem")));
        making.made_ = none.get_future();
        if (made) made(nullptr);
        return making;
    }
    making.video_held_ = true;
    // SDL's GPU device made off the main thread: the window opened meanwhile on the calling thread must not load a
    // graphics library of its own (the host's windows say their graphics are external), and the device claims no
    // window there — `claim` comes later, on the calling thread. Verified on Vulkan (lavapipe, an RTX 4080).
    making.made_ = std::async(std::launch::async, [options, then = std::move(made)]() -> Result<std::unique_ptr<Device>> {
        std::optional<mlibs::trace::Span> span{std::in_place, "device.make", "rhi"};  // its own thread's: what a start waits for, if it does
        auto device = make(options, false);
        span.reset();
        if (!device) {
            if (then) then(nullptr);
            return std::unexpected(device.error());
        }
        if (then) then(device->get());
        return std::unique_ptr<Device>(std::move(*device));
    });
    return making;
}

Result<void> claim(Device& device, std::uint32_t window, bool vsync) {
    SDL_Window* sdl_window = SDL_GetWindowFromID(static_cast<SDL_WindowID>(window));
    if (!sdl_window) return fail(Errc::invalid, std::format("no window has the id {} (SDL_GetWindowID)", window));
    {
        std::scoped_lock lock(made_mutex);
        if (!std::ranges::contains(made_devices, static_cast<const Device*>(&device)))
            return fail(Errc::invalid, "the device was not made by mrender.rhi.sdl (create or create_async): it cannot claim an SDL window");
    }
    return static_cast<SdlDevice&>(device).claim(sdl_window, vsync);
}

Ending::Ending(Ending&& other) noexcept : ended_(std::move(other.ended_)), left_(other.left_), video_held_(std::exchange(other.video_held_, false)) {}

Ending& Ending::operator=(Ending&& other) noexcept {
    if (this != &other) {
        finish();
        ended_ = std::move(other.ended_);
        left_ = other.left_;
        video_held_ = std::exchange(other.video_held_, false);
    }
    return *this;
}

Ending::~Ending() { finish(); }

bool Ending::done() const { return !ended_.valid() || ended_.wait_for(std::chrono::seconds(0)) == std::future_status::ready; }

std::size_t Ending::finish() noexcept {
    if (ended_.valid()) left_ = ended_.get();
    if (std::exchange(video_held_, false) && left_ == 0) video_release();
    return left_;
}

Ending end_async(std::unique_ptr<Device> device, std::packaged_task<void()> before) {
    Ending ending;
    bool ours = false;
    {
        std::scoped_lock lock(made_mutex);
        ours = std::ranges::contains(made_devices, static_cast<const Device*>(device.get()));
    }
    if (!ours) {
        if (before.valid()) before();
        if (device && device->live() > 0) static_cast<void>(device.release());  // as ours: not destroyed under what is still made on it
        return ending;
    }
    auto* made = static_cast<SdlDevice*>(device.get());
    made->release_window();
    made->keep_video();
    ending.video_held_ = true;
    ending.ended_ = std::async(std::launch::async, [gone = std::move(device), first = std::move(before)]() mutable -> std::size_t {
        mlibs::trace::Span span("device.end", "rhi");
        if (first.valid()) first();
        const std::size_t left = gone->live();
        if (left > 0) static_cast<void>(gone.release());
        else gone.reset();
        return left;
    });
    return ending;
}

std::vector<Backend> backends() {
    std::vector<Backend> out;
    for (int i = 0; i < SDL_GetNumGPUDrivers(); ++i)
        if (auto b = backend_of(SDL_GetGPUDriver(i))) out.push_back(*b);
    return out;
}

}  // namespace mrender::rhi::sdl
