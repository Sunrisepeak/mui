// A track matte's content composited over its parent (mrender.vector:gpu): the CPU reference's
// Canvas::composite_matte, step for step. The content's pixel is scaled in 8-bit integers (mul255) by the clip (its
// fractional rectangle and its mask) and by the coverage the matte's pixel gives (raster::matte_coverage: its alpha,
// or its luminance — 0.2125, 0.7154, 0.0721 of the premultiplied channels in 16-bit fixed point — and 255 minus it
// when inverted); the pipeline blends the result source-over (premultiplied), which rounds as the CPU's mul255 does.
//
// Device space: pixels, y down; one quad over the composited box.

struct Params {
    float4 size;  // target width, height, -, -
    float4 box;   // the composited box, device pixels: x0, y0, x1, y1
    float4 mode;  // matte mode (render::MatteMode), -, clip mask (0 or 1), -
    float4 clip;  // the clip rectangle, device: x0, y0, x1, y1 (its fractional edges cover by area)
};
[[vk::binding(0, 1)]] ConstantBuffer<Params> vparams : register(b0, space1);

struct VOut {
    float4 pos : SV_Position;
};

[shader("vertex")]
VOut matte_vs(uint vertex : SV_VertexID) {
    const uint corners[6] = { 0, 1, 2, 1, 3, 2 };
    const uint c = corners[vertex % 6];
    const float2 device = lerp(vparams.box.xy, vparams.box.zw, float2(float(c & 1), float(c >> 1)));
    VOut o;
    o.pos = float4(device.x / vparams.size.x * 2 - 1, 1 - device.y / vparams.size.y * 2, 0, 1);
    return o;
}

// The content and the matte (both target-sized) and the clip mask, read at pixel centres through a nearest sampler.
[[vk::binding(0, 2)]] Sampler2D content : register(t0, space2) : register(s0, space2);
[[vk::binding(1, 2)]] Sampler2D matte : register(t1, space2) : register(s1, space2);
[[vk::binding(2, 2)]] Sampler2D clip_mask : register(t2, space2) : register(s2, space2);
[[vk::binding(0, 3)]] ConstantBuffer<Params> fparams : register(b0, space3);

// render::MatteMode
static const int ALPHA_INVERTED = 1;
static const int LUMINANCE = 2;
static const int LUMINANCE_INVERTED = 3;

uint mul255(uint x, uint y) {
    const uint t = x * y + 128;
    return (t + (t >> 8)) >> 8;
}

uint4 bytes(float4 v) { return uint4(round(saturate(v) * 255.0)); }

uint matte_coverage(uint4 m, int mode) {
    const bool luminance = mode == LUMINANCE || mode == LUMINANCE_INVERTED;
    const uint value = luminance ? (13926 * m.r + 46884 * m.g + 4726 * m.b + 32768) >> 16 : m.a;
    return mode == ALPHA_INVERTED || mode == LUMINANCE_INVERTED ? 255 - value : value;
}

[shader("fragment")]
float4 matte_fs(VOut i) : SV_Target {
    const float2 uv = i.pos.xy / fparams.size.xy;
    uint4 s = bytes(content.SampleLevel(uv, 0));
    if (all(s == 0)) return float4(0, 0, 0, 0);
    uint k = 255;
    const float2 p = i.pos.xy;
    const float2 a = clamp(min(p + 0.5, fparams.clip.zw) - max(p - 0.5, fparams.clip.xy), 0.0, 1.0);
    if (a.x * a.y < 1) k = mul255(k, uint(round(a.x * a.y * 255.0)));
    if (fparams.mode.z != 0) k = mul255(k, bytes(clip_mask.SampleLevel(uv, 0)).r);
    k = mul255(k, matte_coverage(bytes(matte.SampleLevel(uv, 0)), int(fparams.mode.x)));
    if (k != 255) s = uint4(mul255(s.r, k), mul255(s.g, k), mul255(s.b, k), mul255(s.a, k));
    return float4(s) / 255.0;
}
