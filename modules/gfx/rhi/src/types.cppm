// openmui.rhi:types — what a GPU device is asked for: resources by
// description, shaders by code and resource counts, pipelines by state.
//
// The vocabulary is what the rendering features need (architecture §8.2,
// D-33; D-81 widened it from UI scale): 2D colour targets, sampled and
// storage textures, depth and stencil targets (d32), multisampled targets
// resolved at the pass's end, vertex / index / storage buffers, uniforms
// pushed by value, one blend state and one depth test per pipeline, compute.
// No bindless, no GPU timestamps (SDL_GPU has none: issue #3). Mapped thinly
// onto a backend (SDL_GPU first).
export module mlibs.rhi.api:types;

import std;
import mlibs.memory;
import mlibs.error;

export namespace mlibs::rhi {

// ── errors ───────────────────────────────────────────────────────────────

enum class Errc : std::uint8_t {
    unsupported,    // no device, or not what this one can do (the caller falls back)
    invalid,        // a description or a command list that is wrong (a bug)
    out_of_memory,
    device_lost,
    backend,        // the backend failed for its own reason (its message says it)
};
// The codes as the error contract describes them (mlibs.error): `rhi.<code>`
// and the kind a caller takes it as.
[[nodiscard]] constexpr mlibs::error::Description describe(Errc code) noexcept {
    using Kind = mlibs::error::Kind;  // not `using mlibs::error::Kind;`: that is an ICE in GCC 16 (import_entity_module)
    switch (code) {
        case Errc::unsupported: return {"rhi.unsupported", Kind::refused, "not what this device can do", "ask the device what it has (its features and limits) and take the fallback path, the CPU reference"};
        case Errc::invalid: return {"rhi.invalid", Kind::invalid_argument, "a description or a command list that is wrong", "correct the description or the command the message names: it is a bug in the caller"};
        case Errc::out_of_memory: return {"rhi.out-of-memory", Kind::failed, "the device is out of memory", "release what is no longer drawn (textures, buffers) or ask for less, then try again"};
        case Errc::device_lost: return {"rhi.device-lost", Kind::failed, "the device was lost", "make the device again and re-upload what it held; if it keeps happening, report the driver and its log"};
        case Errc::backend: return {"rhi.backend", Kind::failed, "the backend failed", "read the backend's message; try another backend, or the CPU reference, while it is reported"};
    }
    return {"rhi.?", Kind::internal};
}

using Error = mlibs::error::Error<Errc>;

template <class T>
using Result = std::expected<T, Error>;

[[nodiscard]] inline std::unexpected<Error> fail(Errc code, std::string message) {
    return std::unexpected(Error{code, std::move(message)});
}

// ── devices ──────────────────────────────────────────────────────────────

// The GPU API a device drives: SDL_GPU's three (rhi.sdl), and a page's
// WebGPU (rhi.webgpu) and WebGL2 (rhi.webgl).
enum class Backend : std::uint8_t { vulkan, metal, d3d12, webgpu, webgl };
[[nodiscard]] std::string_view name(Backend backend) noexcept;

// Shader code a device accepts, one format per backend family: WGSL for
// WebGPU, and ESSL — GLSL ES 3.00 as rhi.webgl reads it (openmui.shader
// writes it: resources and varyings named for rhi's slots and locations,
// the clip space mapped to GL's at the vertex stage's end).
enum class ShaderFormat : std::uint8_t { spirv, msl, metallib, dxbc, dxil, wgsl, essl };
inline constexpr std::size_t shader_format_count = 7;
[[nodiscard]] std::string_view name(ShaderFormat format) noexcept;
[[nodiscard]] std::optional<ShaderFormat> shader_format(std::string_view name) noexcept;

// A set of shader formats.
struct ShaderFormats {
    std::uint8_t bits = 0;

    [[nodiscard]] constexpr bool has(ShaderFormat f) const noexcept { return (bits >> static_cast<int>(f)) & 1u; }
    constexpr ShaderFormats& add(ShaderFormat f) noexcept {
        bits = static_cast<std::uint8_t>(bits | (1u << static_cast<int>(f)));
        return *this;
    }
    [[nodiscard]] constexpr bool empty() const noexcept { return bits == 0; }
    [[nodiscard]] constexpr ShaderFormats operator&(ShaderFormats o) const noexcept { return {static_cast<std::uint8_t>(bits & o.bits)}; }
    [[nodiscard]] constexpr ShaderFormats operator|(ShaderFormats o) const noexcept { return {static_cast<std::uint8_t>(bits | o.bits)}; }
    // Spelled out, not defaulted: GCC 16.1 crashes comparing a defaulted
    // friend of an exported type from another module.
    friend constexpr bool operator==(ShaderFormats a, ShaderFormats b) noexcept { return a.bits == b.bits; }
};
[[nodiscard]] constexpr ShaderFormats formats(std::initializer_list<ShaderFormat> list) noexcept {
    ShaderFormats s;
    for (ShaderFormat f : list) s.add(f);
    return s;
}

enum class Format : std::uint8_t;
struct Caps {
    Backend       backend = Backend::vulkan;
    std::string   device;                 // what the backend calls the adapter
    ShaderFormats formats;                // the shader formats it accepts
    bool          software = false;       // a CPU implementation (lavapipe, WARP)
    bool          compute = true;
    std::uint32_t max_texture_size = 8192;
    // The most samples per texel an rgba8_unorm colour target (and a d32
    // depth target) can have: 1 when the device cannot multisample.
    std::uint32_t max_samples = 1;
    // How finely it keeps a corner's place on the screen before it rasterizes: 1/2^bits of a pixel (Vulkan's
    // `subPixelPrecisionBits`; 4 its least). Which pixels an edge covers follows it, so a reference held to
    // the device rasterizes the same way. 8: desktop devices and lavapipe; 4: SwiftShader in Chrome (red 107).
    std::uint32_t subpixel_bits = 8;
    bool          depth = false;  // d32_float and d32_float_s8 depth targets
    // How many colour targets one render pass may write (1…max_color_targets): a fragment's outputs
    // 0, 1, … each to its own texture. 1: a pass has one.
    std::uint32_t max_color_targets = 1;
    // Whether each colour target of a pass blends its own way. false: the targets after the first blend
    // as the first does, and a pipeline that asks otherwise is refused as unsupported (WebGL2 without
    // OES_draw_buffers_indexed).
    bool independent_blend = true;
    // Which pictures kept as blocks it samples (`is_blocks`): BC7 (desktop devices), ETC2 with EAC's cover and
    // ASTC's 4 × 4 (phones; a software device often all three). A picture packed once (KTX2, mlibs.image.ktx2)
    // is unpacked to whichever is here, and to rgba8_unorm where none is.
    bool bc7 = false;
    bool etc2 = false;
    bool astc = false;
    [[nodiscard]] constexpr bool samples_blocks(Format format) const noexcept;
};

// How finely a device keeps a corner, where its API does not say (WebGPU, WebGL2): by the adapter's name, whatever
// its case. SwiftShader as Chrome builds it: 4, its legacy precision (red 107, measured); any other: 8.
[[nodiscard]] constexpr std::uint32_t subpixel_bits_of(std::string_view adapter) noexcept {
    constexpr std::string_view swiftshader = "swiftshader";
    const auto lower = [](char letter) { return letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter - 'A' + 'a') : letter; };
    for (std::size_t at = 0; at + swiftshader.size() <= adapter.size(); ++at) {
        std::size_t same = 0;
        while (same < swiftshader.size() && lower(adapter[at + same]) == swiftshader[same]) ++same;
        if (same == swiftshader.size()) return 4;
    }
    return 8;
}

// The most colour targets of a pass on any device: the first, and this many more.
inline constexpr std::uint32_t max_color_targets = 4;
inline constexpr std::uint32_t max_more_targets = max_color_targets - 1;

// ── resources ────────────────────────────────────────────────────────────

struct BufferTag;
struct TextureTag;
struct SamplerTag;
struct GraphicsPipelineTag;
struct ComputePipelineTag;
using Buffer           = memory::Handle<BufferTag>;
using Texture          = memory::Handle<TextureTag>;
using Sampler          = memory::Handle<SamplerTag>;
using GraphicsPipeline = memory::Handle<GraphicsPipelineTag>;
using ComputePipeline  = memory::Handle<ComputePipelineTag>;

enum class Format : std::uint8_t {
    rgba8_unorm,    // the renderer's premultiplied RGBA, byte order R G B A
    bgra8_unorm,    // what swapchains often are
    r8_unorm,       // coverage masks, glyph atlases
    rgba16_float,   // effects' intermediate layers
    r32_float,      // one 32-bit float: a distance, an id; read through a nearest sampler (filtered: not portable — WebGPU)
    r32_uint,       // object ids (pixel provenance)
    d32_float,      // depth
    d32_float_s8,   // depth and an 8-bit stencil
    // Pictures kept as blocks: 4 × 4 texels of four parts in 16 bytes (a byte a texel), unpacked by the device
    // as it samples. `_srgb`: the bytes are colours as a display shows them, and a sample is their light (the
    // curve taken off each texel before any are mixed). Uploaded and sampled, nothing else (`Caps::bc7`,
    // `etc2`, `astc`); its sides are whole blocks (WebGPU's and Direct3D's rule: a picture of another size is
    // uploaded unpacked), its smaller levels whatever halving gives.
    bc7_unorm,
    bc7_srgb,
    etc2_rgba8_unorm,
    etc2_rgba8_srgb,
    astc_4x4_unorm,
    astc_4x4_srgb,
};
inline constexpr std::size_t format_count = 14;
// A side of a block in texels, and a block's bytes.
inline constexpr std::uint32_t block_side = 4;
inline constexpr std::uint32_t block_bytes = 16;
[[nodiscard]] constexpr bool is_blocks(Format format) noexcept { return format >= Format::bc7_unorm && format <= Format::astc_4x4_srgb; }
[[nodiscard]] constexpr bool is_depth(Format format) noexcept { return format == Format::d32_float || format == Format::d32_float_s8; }
[[nodiscard]] std::string_view name(Format format) noexcept;
// A texel's bytes; 0 for a format of blocks (`row_bytes`, `rows_of`).
[[nodiscard]] std::uint32_t bytes_per_pixel(Format format) noexcept;
// What an upload of a region holds: `rows_of(format, height)` rows, each of `row_bytes(format, width)` bytes —
// a row of texels, or of blocks (a region of blocks is whole blocks: a width or a height that is not a
// multiple of four is the last block's, at a level's edge).
[[nodiscard]] constexpr std::uint32_t rows_of(Format format, std::uint32_t height) noexcept {
    return is_blocks(format) ? (height + block_side - 1) / block_side : height;
}
[[nodiscard]] std::size_t row_bytes(Format format, std::uint32_t width) noexcept;
constexpr bool Caps::samples_blocks(Format format) const noexcept {
    switch (format) {
        case Format::bc7_unorm:
        case Format::bc7_srgb: return bc7;
        case Format::etc2_rgba8_unorm:
        case Format::etc2_rgba8_srgb: return etc2;
        case Format::astc_4x4_unorm:
        case Format::astc_4x4_srgb: return astc;
        default: return false;
    }
}

// Usage flags: what a resource will be used for, declared up front.
enum class TextureUsage : std::uint8_t {
    none          = 0,
    sampled       = 1 << 0,  // read through a sampler in vertex or fragment shaders
    color_target  = 1 << 1,  // rendered to
    storage_read  = 1 << 2,  // read as a storage texture by vertex or fragment shaders
    compute_read  = 1 << 3,  // read as a storage texture by compute shaders
    compute_write = 1 << 4,  // written by compute shaders
    depth_target  = 1 << 5,  // a render pass's depth (and stencil) attachment
};
enum class BufferUsage : std::uint8_t {
    none          = 0,
    vertex        = 1 << 0,
    index         = 1 << 1,
    indirect      = 1 << 2,
    storage_read  = 1 << 3,  // read by vertex or fragment shaders
    compute_read  = 1 << 4,
    compute_write = 1 << 5,
};
[[nodiscard]] constexpr TextureUsage operator|(TextureUsage a, TextureUsage b) noexcept {
    return static_cast<TextureUsage>(static_cast<std::uint8_t>(a) | static_cast<std::uint8_t>(b));
}
[[nodiscard]] constexpr BufferUsage operator|(BufferUsage a, BufferUsage b) noexcept {
    return static_cast<BufferUsage>(static_cast<std::uint8_t>(a) | static_cast<std::uint8_t>(b));
}
[[nodiscard]] constexpr bool has(TextureUsage set, TextureUsage u) noexcept {
    return (static_cast<std::uint8_t>(set) & static_cast<std::uint8_t>(u)) != 0;
}
[[nodiscard]] constexpr bool has(BufferUsage set, BufferUsage u) noexcept {
    return (static_cast<std::uint8_t>(set) & static_cast<std::uint8_t>(u)) != 0;
}

struct BufferDesc {
    std::uint32_t    size = 0;   // bytes
    BufferUsage      usage = BufferUsage::vertex;
    std::string_view label;
};

struct TextureDesc {
    Format           format = Format::rgba8_unorm;
    std::uint32_t    width = 0;
    std::uint32_t    height = 0;
    TextureUsage     usage = TextureUsage::sampled;
    std::string_view label;
    // Samples per texel: 1, or 2, 4, 8 for a multisampled target (rendered
    // to and resolved, never sampled; Caps::max_samples).
    std::uint32_t    samples = 1;
    // How many levels it has: level 0 its whole size, each after it half the one before (never under 1
    // texel a side; `levels_of` is the most a size has). A texture of several is uploaded a level at a time
    // and sampled — the level by how many texels a pixel covers, or the one a shader names — and is
    // nothing else: not a target, not read back, not copied.
    std::uint32_t    levels = 1;
};

// A side of `extent` texels at `level`.
[[nodiscard]] constexpr std::uint32_t level_extent(std::uint32_t extent, std::uint32_t level) noexcept {
    return level >= 32 ? 1u : std::max(extent >> level, 1u);
}
// The most levels a texture of this size has: down to 1 × 1.
[[nodiscard]] constexpr std::uint32_t levels_of(std::uint32_t width, std::uint32_t height) noexcept {
    return static_cast<std::uint32_t>(std::bit_width(std::max({width, height, 1u})));
}

enum class Filter : std::uint8_t { nearest, linear };
enum class AddressMode : std::uint8_t { clamp, repeat, mirror };

struct SamplerDesc {
    Filter      min = Filter::linear;
    Filter      mag = Filter::linear;
    AddressMode u = AddressMode::clamp;
    AddressMode v = AddressMode::clamp;
    // Between a texture's levels: the nearer one, or the two about the place mixed.
    Filter      between = Filter::nearest;
};

// A rectangle of texels.
struct Region {
    std::uint32_t x = 0, y = 0, width = 0, height = 0;
    friend constexpr bool operator==(Region a, Region b) noexcept {
        return a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height;
    }
};

// ── shaders ──────────────────────────────────────────────────────────────

enum class Stage : std::uint8_t { vertex, fragment, compute };
[[nodiscard]] std::string_view name(Stage stage) noexcept;

struct ShaderCode {
    ShaderFormat              format = ShaderFormat::spirv;
    std::span<const std::byte> bytes;  // MSL, WGSL and ESSL are text, the others binary
};

// One entry point: its code in every format it was compiled to, and the
// resources it binds, by kind (backends need the counts at creation). Slots
// follow SDL_GPU's convention, which the Slang compiler step checks: for
// vertex and fragment shaders sampled textures, storage textures, storage
// buffers and uniform buffers each from slot 0; for compute shaders the
// read-only and the read-write resources, then the uniform buffers.
struct ShaderDesc {
    Stage                       stage = Stage::vertex;
    std::string_view            entry;
    std::span<const ShaderCode> code;
    std::uint32_t               samplers = 0;          // sampled textures (combined with their sampler)
    std::uint32_t               storage_textures = 0;  // read-only
    std::uint32_t               storage_buffers = 0;   // read-only
    std::uint32_t               uniform_buffers = 0;
    std::uint32_t               rw_storage_textures = 0;  // compute only
    std::uint32_t               rw_storage_buffers = 0;   // compute only
    std::array<std::uint32_t, 3> threads{1, 1, 1};        // compute only: the work group size
    std::string_view            label;

    [[nodiscard]] const ShaderCode* code_for(ShaderFormat f) const noexcept {
        for (const ShaderCode& c : code)
            if (c.format == f) return &c;
        return nullptr;
    }
    [[nodiscard]] ShaderFormats formats() const noexcept {
        ShaderFormats s;
        for (const ShaderCode& c : code) s.add(c.format);
        return s;
    }
};

enum class VertexFormat : std::uint8_t { float1, float2, float3, float4, ubyte4_norm, uint1 };
[[nodiscard]] std::uint32_t size_of(VertexFormat format) noexcept;

struct VertexAttribute {
    std::uint32_t location = 0;  // the shader's TEXCOORD<n> / location n
    VertexFormat  format = VertexFormat::float2;
    std::uint32_t offset = 0;
};

// The layout of the vertex buffer bound at its index in the pipeline's list.
struct VertexBufferLayout {
    std::uint32_t                    stride = 0;
    bool                             per_instance = false;
    std::span<const VertexAttribute> attributes;
};

enum class BlendFactor : std::uint8_t {
    zero, one, src_color, one_minus_src_color, dst_color, one_minus_dst_color,
    src_alpha, one_minus_src_alpha, dst_alpha, one_minus_dst_alpha,
};
enum class BlendOp : std::uint8_t { add, subtract, reverse_subtract, min, max };

struct Blend {
    bool        enabled = false;
    BlendFactor src_color = BlendFactor::one, dst_color = BlendFactor::zero;
    BlendOp     color_op = BlendOp::add;
    BlendFactor src_alpha = BlendFactor::one, dst_alpha = BlendFactor::zero;
    BlendOp     alpha_op = BlendOp::add;

    // Source over destination, premultiplied: openmui's normal compositing.
    [[nodiscard]] static constexpr Blend premultiplied() noexcept {
        return {true, BlendFactor::one, BlendFactor::one_minus_src_alpha, BlendOp::add,
                BlendFactor::one, BlendFactor::one_minus_src_alpha, BlendOp::add};
    }
    [[nodiscard]] static constexpr Blend additive() noexcept {
        return {true, BlendFactor::one, BlendFactor::one, BlendOp::add, BlendFactor::one, BlendFactor::one, BlendOp::add};
    }
    [[nodiscard]] static constexpr Blend replace() noexcept { return {}; }
    friend constexpr bool operator==(Blend a, Blend b) noexcept {
        return a.enabled == b.enabled && a.src_color == b.src_color && a.dst_color == b.dst_color && a.color_op == b.color_op &&
               a.src_alpha == b.src_alpha && a.dst_alpha == b.dst_alpha && a.alpha_op == b.alpha_op;
    }
};

enum class Topology : std::uint8_t { triangle_list, triangle_strip, line_list };

enum class Compare : std::uint8_t { never, less, equal, less_equal, greater, not_equal, greater_equal, always };
[[nodiscard]] std::string_view name(Compare compare) noexcept;

// The depth test: a fragment is kept when `compare(its depth, the target's)`
// holds, and writes its depth when `write`.
struct DepthState {
    bool    test = false;
    bool    write = false;
    Compare compare = Compare::less_equal;
    friend constexpr bool operator==(DepthState, DepthState) = default;
};

// A colour target of a pipeline after its first.
struct MoreTarget {
    Format format = Format::rgba8_unorm;
    Blend  blend = Blend::premultiplied();
};

struct GraphicsPipelineDesc {
    const ShaderDesc*                   vertex = nullptr;
    const ShaderDesc*                   fragment = nullptr;
    std::span<const VertexBufferLayout> vertex_buffers;
    Format                              target = Format::rgba8_unorm;
    Blend                               blend = Blend::premultiplied();
    Topology                            topology = Topology::triangle_list;
    // The depth attachment's format the pipeline renders with (none: no
    // depth), the test, and the samples per texel of its targets.
    std::optional<Format>               depth_target;
    DepthState                          depth;
    std::uint32_t                       samples = 1;
    // The colour targets after the first (Caps::max_color_targets): the fragment's outputs 1, 2, …,
    // each with its format and how it is blended.
    std::span<const MoreTarget>         more_targets;
    std::string_view                    label;
};

struct ComputePipelineDesc {
    const ShaderDesc* shader = nullptr;
    std::string_view  label;
};

// What a pipeline's shaders bind, by kind: what validation checks slots against.
struct Counts {
    std::uint32_t samplers = 0, storage_textures = 0, storage_buffers = 0, uniform_buffers = 0;
    std::uint32_t rw_storage_textures = 0, rw_storage_buffers = 0;
    friend constexpr bool operator==(Counts a, Counts b) noexcept {
        return a.samplers == b.samplers && a.storage_textures == b.storage_textures && a.storage_buffers == b.storage_buffers &&
               a.uniform_buffers == b.uniform_buffers && a.rw_storage_textures == b.rw_storage_textures &&
               a.rw_storage_buffers == b.rw_storage_buffers;
    }
};
[[nodiscard]] constexpr Counts counts(const ShaderDesc& d) noexcept {
    return {d.samplers, d.storage_textures, d.storage_buffers, d.uniform_buffers, d.rw_storage_textures, d.rw_storage_buffers};
}
struct GraphicsPipelineInfo {
    Counts                vertex, fragment;
    std::uint32_t         vertex_buffers = 0;
    Format                target = Format::rgba8_unorm;
    std::optional<Format> depth;
    std::uint32_t         samples = 1;
    // The formats of the targets after the first, `more` of them.
    std::array<Format, max_more_targets> more_targets{};
    std::uint32_t                        more = 0;
};
// What `d` is described as once made: what a device keeps and validation reads.
[[nodiscard]] GraphicsPipelineInfo info_of(const GraphicsPipelineDesc& d) noexcept;
struct ComputePipelineInfo {
    Counts shader;
};

// What a submission is waited on by.
struct Submission {
    std::uint64_t id = 0;
    friend constexpr bool operator==(Submission a, Submission b) noexcept { return a.id == b.id; }
};
// What was asked to be read back and is on its way (Device::begin_read).
struct Reading {
    std::uint64_t id = 0;
};

// What makes a description wrong before any backend sees it ("" when it is
// right): sizes, usages, the stages and counts of shaders.
[[nodiscard]] std::string check(const BufferDesc& d);
[[nodiscard]] std::string check(const TextureDesc& d, const Caps& caps);
[[nodiscard]] std::string check(const ShaderDesc& d, ShaderFormats accepted);
[[nodiscard]] std::string check(const GraphicsPipelineDesc& d, ShaderFormats accepted);
[[nodiscard]] std::string check(const ComputePipelineDesc& d, ShaderFormats accepted);

}  // namespace mlibs::rhi
