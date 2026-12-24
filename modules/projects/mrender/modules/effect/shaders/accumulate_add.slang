// accumulate_add: one sub-frame of a shutter added to the sums, a pixel an invocation: each byte of
// its premultiplied RGBA times the frame's weight, in integers (the CPU reference's arithmetic, so
// the sums are the same bits). `first`: the sums are set rather than added to (a new shutter).
[[vk::binding(0, 0)]] Sampler2D frame : register(t0, space0) : register(s0, space0);
[[vk::binding(0, 1)]] RWStructuredBuffer<uint4> sums : register(u0, space1);
struct Run {
    uint4 size;  // width, height, the frame's weight (of 65536), first (1: set, 0: add)
};
[[vk::binding(0, 2)]] ConstantBuffer<Run> run : register(b0, space2);

[shader("compute")]
[numthreads(8, 8, 1)]
void accumulate_add_cs(uint3 id : SV_DispatchThreadID) {
    if (id.x >= run.size.x || id.y >= run.size.y) return;
    // The byte read back exactly: an rgba8 texel is c / 255, and round(c / 255 * 255) is c.
    const uint4 texel = uint4(round(saturate(frame.SampleLevel((float2(id.xy) + 0.5) / float2(run.size.xy), 0)) * 255.0));
    const uint index = id.y * run.size.x + id.x;
    const uint4 weighted = texel * run.size.z;
    sums[index] = run.size.w != 0 ? weighted : sums[index] + weighted;
}
