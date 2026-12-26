// A surface at a pixel as a picture of half floats holds it: the normal folded onto a square (two numbers), and how
// far from the eye in two parts — the half float at or just under it, and what is left over, which a half float holds
// to about a two-thousandth of the step between those two. 0 far: nothing there.

// A half float ends at 65504: what is farther than this is told as this, and a reader takes it for farther than is known.
static const float farthest_known = 65024.0;

float4 folded_far(float3 normal, float far_off) {
    const float3 folded = normal / (abs(normal.x) + abs(normal.y) + abs(normal.z));
    float2 on_square = folded.xy;
    if (folded.z < 0) on_square = (1.0 - abs(folded.yx)) * float2(folded.x >= 0 ? 1 : -1, folded.y >= 0 ? 1 : -1);
    const float far = min(far_off, farthest_known);
    const float coarse = asfloat(asuint(far) & 0xffffe000u);  // the bits of fraction a half float holds: ten
    return float4(on_square, coarse, far - coarse);
}
// The normal folded onto that square, unfolded (of length 1).
float3 unfolded_normal(float2 on_square) {
    float3 normal = float3(on_square, 1.0 - abs(on_square.x) - abs(on_square.y));
    if (normal.z < 0) normal.xy = (1.0 - abs(normal.yx)) * float2(normal.x >= 0 ? 1 : -1, normal.y >= 0 ? 1 : -1);
    return normalize(normal);
}
// How far what such a picture holds is from the eye.
float far_of(float4 held) { return held.z + held.w; }
