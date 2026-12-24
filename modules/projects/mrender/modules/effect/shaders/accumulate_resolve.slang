// accumulate_resolve: the sums of a shutter's sub-frames to bytes, (sum + 2^15) >> 16 per channel —
// the weights add up to 2^16, so this is the weighted mean rounded half up, as the CPU reference.
[[vk::binding(0, 0)]] StructuredBuffer<uint4> sums : register(t0, space0);
// rgba8: the result's format (WGSL declares it; SPIR-V and the others take it too).
[[vk::binding(0, 1)]] [format("rgba8")] RWTexture2D<float4> result : register(u0, space1);
struct Run {
    uint4 size;  // width, height
};
[[vk::binding(0, 2)]] ConstantBuffer<Run> run : register(b0, space2);

[shader("compute")]
[numthreads(8, 8, 1)]
void accumulate_resolve_cs(uint3 id : SV_DispatchThreadID) {
    if (id.x >= run.size.x || id.y >= run.size.y) return;
    const uint4 mean = (sums[id.y * run.size.x + id.x] + 32768u) >> 16;
    result[int2(id.xy)] = float4(mean) / 255.0;
}
