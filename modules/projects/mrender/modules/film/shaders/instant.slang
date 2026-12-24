// An instant's light, so much of it, added to those before it (mrender.film's `Film::expose`). Drawn over the whole
// picture by plane.slang's `cover_vs`.
struct VOut {
    float4 clip : SV_Position;
};

struct Weight {
    float4 share;  // x: the instant's; yz: one over the picture's width and height
};
[[vk::binding(0, 3)]] ConstantBuffer<Weight> weight : register(b0, space3);
[[vk::binding(0, 2)]] Sampler2D instant : register(t0, space2) : register(s0, space2);
[shader("fragment")]
float4 added_fs(VOut point) : SV_Target { return float4(instant.SampleLevel(point.clip.xy * weight.share.yz, 0).rgb * weight.share.x, 1); }
