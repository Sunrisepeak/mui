module mlibs.rhi.api;

import std;
import mlibs.message;

namespace mlibs::rhi {

std::string_view name(Backend backend) noexcept {
    switch (backend) {
        case Backend::vulkan: return "vulkan";
        case Backend::metal: return "metal";
        case Backend::d3d12: return "d3d12";
        case Backend::webgpu: return "webgpu";
        case Backend::webgl: return "webgl";
    }
    return "?";
}

namespace {
constexpr std::array<std::string_view, shader_format_count> shader_format_names{"spirv", "msl", "metallib", "dxbc", "dxil", "wgsl", "essl"};
}

std::string_view name(ShaderFormat format) noexcept { return shader_format_names[static_cast<std::size_t>(format)]; }

std::optional<ShaderFormat> shader_format(std::string_view n) noexcept {
    for (std::size_t i = 0; i < shader_format_names.size(); ++i)
        if (shader_format_names[i] == n) return static_cast<ShaderFormat>(i);
    return std::nullopt;
}

std::string_view name(Format format) noexcept {
    switch (format) {
        case Format::rgba8_unorm: return "rgba8_unorm";
        case Format::bgra8_unorm: return "bgra8_unorm";
        case Format::r8_unorm: return "r8_unorm";
        case Format::rgba16_float: return "rgba16_float";
        case Format::r32_float: return "r32_float";
        case Format::r32_uint: return "r32_uint";
        case Format::d32_float: return "d32_float";
        case Format::d32_float_s8: return "d32_float_s8";
        case Format::bc7_unorm: return "bc7_unorm";
        case Format::bc7_srgb: return "bc7_srgb";
        case Format::etc2_rgba8_unorm: return "etc2_rgba8_unorm";
        case Format::etc2_rgba8_srgb: return "etc2_rgba8_srgb";
        case Format::astc_4x4_unorm: return "astc_4x4_unorm";
        case Format::astc_4x4_srgb: return "astc_4x4_srgb";
    }
    return "?";
}

std::string_view name(Compare compare) noexcept {
    constexpr std::array<std::string_view, 8> names{"never", "less", "equal", "less_equal", "greater", "not_equal", "greater_equal", "always"};
    return names[static_cast<std::size_t>(compare)];
}

std::uint32_t bytes_per_pixel(Format format) noexcept {
    switch (format) {
        case Format::rgba8_unorm:
        case Format::bgra8_unorm:
        case Format::r32_float:
        case Format::r32_uint:
        case Format::d32_float: return 4;
        case Format::d32_float_s8: return 8;
        case Format::r8_unorm: return 1;
        case Format::rgba16_float: return 8;
        default: return 0;  // blocks
    }
}

std::size_t row_bytes(Format format, std::uint32_t width) noexcept {
    if (is_blocks(format)) return std::size_t{(width + block_side - 1) / block_side} * block_bytes;
    return std::size_t{width} * bytes_per_pixel(format);
}

std::string_view name(Stage stage) noexcept {
    switch (stage) {
        case Stage::vertex: return "vertex";
        case Stage::fragment: return "fragment";
        case Stage::compute: return "compute";
    }
    return "?";
}

std::uint32_t size_of(VertexFormat format) noexcept {
    switch (format) {
        case VertexFormat::float1: return 4;
        case VertexFormat::float2: return 8;
        case VertexFormat::float3: return 12;
        case VertexFormat::float4: return 16;
        case VertexFormat::ubyte4_norm: return 4;
        case VertexFormat::uint1: return 4;
    }
    return 0;
}

std::string check(const BufferDesc& d) {
    if (d.size == 0) return "a buffer of 0 bytes";
    if (d.usage == BufferUsage::none) return "a buffer with no usage";
    return {};
}

std::string check(const TextureDesc& d, const Caps& caps) {
    if (d.width == 0 || d.height == 0) return mlibs::message::format("a texture of {}×{}", d.width, d.height);
    if (d.width > caps.max_texture_size || d.height > caps.max_texture_size)
        return mlibs::message::format("a texture of {}×{}: this device's largest is {}", d.width, d.height, caps.max_texture_size);
    if (d.usage == TextureUsage::none) return "a texture with no usage";
    if (d.samples != 1 && d.samples != 2 && d.samples != 4 && d.samples != 8) return mlibs::message::format("{} samples a texel (1, 2, 4 or 8)", d.samples);
    if (d.samples > caps.max_samples)
        return mlibs::message::format("{} samples a texel: this device multisamples to {} at most", d.samples, caps.max_samples);
    const bool target = has(d.usage, TextureUsage::color_target) || has(d.usage, TextureUsage::depth_target);
    if (d.samples > 1 && (!target || has(d.usage, TextureUsage::sampled) || has(d.usage, TextureUsage::storage_read) ||
                          has(d.usage, TextureUsage::compute_read) || has(d.usage, TextureUsage::compute_write)))
        return "a multisampled texture is only a render target (resolve it into one that is sampled)";
    if (is_blocks(d.format)) {
        if (d.usage != TextureUsage::sampled || d.samples != 1)
            return mlibs::message::format("a {} texture is uploaded and sampled; nothing else", name(d.format));
        if (d.width % block_side || d.height % block_side)
            return mlibs::message::format("a {} texture of {}×{}: its sides are whole blocks ({} texels)", name(d.format), d.width, d.height, block_side);
    }
    if (is_depth(d.format)) {
        if (!caps.depth) return mlibs::message::format("this device has no {} depth targets", name(d.format));
        if (!has(d.usage, TextureUsage::depth_target)) return mlibs::message::format("a {} texture is a depth target", name(d.format));
        if (has(d.usage, TextureUsage::color_target) || has(d.usage, TextureUsage::storage_read) || has(d.usage, TextureUsage::compute_read) ||
            has(d.usage, TextureUsage::compute_write))
            return mlibs::message::format("a {} texture is a depth target, and may be sampled; nothing else", name(d.format));
    } else if (has(d.usage, TextureUsage::depth_target)) {
        return mlibs::message::format("{} is not a depth format (d32_float, d32_float_s8)", name(d.format));
    }
    const bool storage = has(d.usage, TextureUsage::storage_read) || has(d.usage, TextureUsage::compute_read) ||
                         has(d.usage, TextureUsage::compute_write);
    if (storage && (d.format == Format::bgra8_unorm))
        return mlibs::message::format("{} cannot be a storage texture (rgba8_unorm, rgba16_float, r32_float or r32_uint can)", name(d.format));
    if (d.levels == 0 || d.levels > levels_of(d.width, d.height))
        return mlibs::message::format("a texture of {}×{} with {} levels (1 to {})", d.width, d.height, d.levels, levels_of(d.width, d.height));
    if (d.levels > 1 && d.usage != TextureUsage::sampled) return "a texture of several levels is uploaded and sampled; nothing else";
    return {};
}

std::string check(const ShaderDesc& d, ShaderFormats accepted) {
    if (d.entry.empty()) return "a shader without an entry point";
    if (d.code.empty()) return mlibs::message::format("the shader `{}` has no code", d.entry);
    if ((d.formats() & accepted).empty()) {
        std::string have, want;
        for (const ShaderCode& c : d.code) have += mlibs::message::format("{}{}", have.empty() ? "" : ", ", name(c.format));
        for (std::size_t i = 0; i < shader_format_count; ++i)
            if (accepted.has(static_cast<ShaderFormat>(i)))
                want += mlibs::message::format("{}{}", want.empty() ? "" : ", ", name(static_cast<ShaderFormat>(i)));
        return mlibs::message::format("the shader `{}` is compiled to {}; this device takes {}", d.entry, have, want);
    }
    for (const ShaderCode& c : d.code)
        if (c.bytes.empty()) return mlibs::message::format("the shader `{}` has empty {} code", d.entry, name(c.format));
    if (d.stage != Stage::compute && (d.rw_storage_textures || d.rw_storage_buffers))
        return mlibs::message::format("the {} shader `{}` declares read-write storage; only compute shaders write storage", name(d.stage), d.entry);
    if (d.stage == Stage::compute && (d.threads[0] == 0 || d.threads[1] == 0 || d.threads[2] == 0))
        return mlibs::message::format("the compute shader `{}` has a work group of {}×{}×{}", d.entry, d.threads[0], d.threads[1], d.threads[2]);
    return {};
}

std::string check(const GraphicsPipelineDesc& d, ShaderFormats accepted) {
    if (!d.vertex || !d.fragment) return "a graphics pipeline needs a vertex and a fragment shader";
    if (d.vertex->stage != Stage::vertex) return mlibs::message::format("`{}` is a {} shader, not a vertex shader", d.vertex->entry, name(d.vertex->stage));
    if (d.fragment->stage != Stage::fragment)
        return mlibs::message::format("`{}` is a {} shader, not a fragment shader", d.fragment->entry, name(d.fragment->stage));
    if (auto e = check(*d.vertex, accepted); !e.empty()) return e;
    if (auto e = check(*d.fragment, accepted); !e.empty()) return e;
    std::vector<std::uint32_t> locations;
    for (std::size_t slot = 0; slot < d.vertex_buffers.size(); ++slot) {
        const VertexBufferLayout& b = d.vertex_buffers[slot];
        if (b.stride == 0) return mlibs::message::format("vertex buffer {} has a stride of 0", slot);
        for (const VertexAttribute& a : b.attributes) {
            if (a.offset + size_of(a.format) > b.stride)
                return mlibs::message::format("the attribute at location {} ends at byte {}, past the stride {} of vertex buffer {}", a.location,
                                   a.offset + size_of(a.format), b.stride, slot);
            if (std::ranges::contains(locations, a.location)) return mlibs::message::format("two vertex attributes at location {}", a.location);
            locations.push_back(a.location);
        }
    }
    if (is_depth(d.target)) return mlibs::message::format("a pipeline's colour target cannot be {}", name(d.target));
    if (d.depth_target && !is_depth(*d.depth_target)) return mlibs::message::format("{} is not a depth format (d32_float, d32_float_s8)", name(*d.depth_target));
    if ((d.depth.test || d.depth.write) && !d.depth_target) return "a depth test or write needs the pipeline's depth_target format";
    if (d.samples != 1 && d.samples != 2 && d.samples != 4 && d.samples != 8) return mlibs::message::format("{} samples a texel (1, 2, 4 or 8)", d.samples);
    return {};
}

std::string check(const ComputePipelineDesc& d, ShaderFormats accepted) {
    if (!d.shader) return "a compute pipeline needs a shader";
    if (d.shader->stage != Stage::compute) return mlibs::message::format("`{}` is a {} shader, not a compute shader", d.shader->entry, name(d.shader->stage));
    return check(*d.shader, accepted);
}

GraphicsPipelineInfo info_of(const GraphicsPipelineDesc& d) noexcept {
    GraphicsPipelineInfo info{counts(*d.vertex), counts(*d.fragment), static_cast<std::uint32_t>(d.vertex_buffers.size()), d.target, d.depth_target, d.samples, {}, 0};
    for (const MoreTarget& another : d.more_targets) info.more_targets[info.more++] = another.format;
    return info;
}

}  // namespace mlibs::rhi
