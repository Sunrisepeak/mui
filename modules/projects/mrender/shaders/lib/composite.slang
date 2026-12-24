// What the composites over a parent's pixels share (mrender.vector:gpu's blend and matte): one quad over the
// composited box, and the CPU reference's arithmetic on 8-bit channels — mul255, and the clip's cover.
//
// Device space: pixels, y down.

struct Params {
    float4 size;  // target width, height, -, -
    float4 box;   // the composited box, device pixels: x0, y0, x1, y1
    float4 mode;  // the pass's own (x, and y where it says); z: clip mask (0 or 1)
    float4 clip;  // the clip rectangle, device: x0, y0, x1, y1 (its fractional edges cover by area)
};
[[vk::binding(0, 1)]] ConstantBuffer<Params> vparams : register(b0, space1);

struct VOut {
    float4 pos : SV_Position;
};

VOut box_corner(uint vertex) {
    const uint corners[6] = { 0, 1, 2, 1, 3, 2 };
    const uint c = corners[vertex % 6];
    const float2 device = lerp(vparams.box.xy, vparams.box.zw, float2(float(c & 1), float(c >> 1)));
    VOut o;
    o.pos = float4(device.x / vparams.size.x * 2 - 1, 1 - device.y / vparams.size.y * 2, 0, 1);
    return o;
}

// The clip mask (target-sized), read at pixel centres through a nearest sampler.
[[vk::binding(2, 2)]] Sampler2D clip_mask : register(t2, space2) : register(s2, space2);
[[vk::binding(0, 3)]] ConstantBuffer<Params> fparams : register(b0, space3);

uint mul255(uint x, uint y) {
    const uint t = x * y + 128;
    return (t + (t >> 8)) >> 8;
}

uint4 bytes(float4 v) { return uint4(round(saturate(v) * 255.0)); }

// `k` (0 … 255) under the clip at the pixel whose centre is `p` (`uv` in the targets): its rectangle by area,
// then its mask.
uint clipped(uint k, float2 p, float2 uv) {
    const float2 a = clamp(min(p + 0.5, fparams.clip.zw) - max(p - 0.5, fparams.clip.xy), 0.0, 1.0);
    if (a.x * a.y < 1) k = mul255(k, uint(round(a.x * a.y * 255.0)));
    if (fparams.mode.z != 0) k = mul255(k, bytes(clip_mask.SampleLevel(uv, 0)).r);
    return k;
}
