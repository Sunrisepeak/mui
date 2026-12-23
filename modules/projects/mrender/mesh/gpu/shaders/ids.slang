// Who drew a pixel, on a device: the mesh pass's corners again, and for each pixel the number of its draw (its
// place in the frame's draws, and one more: 0 is "nothing"). The same faces as the colour pass — one turned
// away is not drawn.
#include "lib/corners.slang"
#include "lib/whole.slang"

struct VOut {
    float4 clip : SV_Position;
    float3 place : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float4 uv : TEXCOORD2;  // by the mesh's first set of texture coordinates, and by its second
    float  hides : TEXCOORD3;  // the mesh's own colour's fourth
};
[shader("vertex")]
VOut ids_vs(VIn corner) {
    VOut made;
    made.clip = clip_of(corner.position);
    made.place = place_of(corner.position);
    made.normal = normal_of(corner.normal);
    made.uv = float4(corner.uv, corner.second), made.hides = corner.colour.a;
    return made;
}

struct Who {
    float4 eye;     // w: 1 or −1 — a pixel whose depth is past the half that way is beyond the view's far cut; 2 or −2: there is no cut to make here
    uint   number;  // the draw's place and one more
    uint   spare0, spare1, spare2;
    Whole  whole;
};
[[vk::binding(0, 3)]] ConstantBuffer<Who> who : register(b0, space3);

[shader("fragment")]
uint ids_fs(VOut point, bool front : SV_IsFrontFace) : SV_Target {
    const float2 right = ddx(placed(who.whole, point.uv)), down = ddy(placed(who.whole, point.uv));
    if (left_out(who.whole, who.eye.w, point.clip.z, point.hides, point.uv, front, right, down)) discard;
    return who.number;
}

// The same as a number a float holds exactly (below 2²⁴): what the resolve over time compares between frames,
// read as any other picture is.
[shader("fragment")]
float4 who_fs(VOut point, bool front : SV_IsFrontFace) : SV_Target {
    const float2 right = ddx(placed(who.whole, point.uv)), down = ddy(placed(who.whole, point.uv));
    if (left_out(who.whole, who.eye.w, point.clip.z, point.hides, point.uv, front, right, down)) discard;
    return float4(float(who.number), 0, 0, 1);
}

// The surface at a pixel, in a picture of half floats: the normal folded onto a square (two numbers), and how
// far from the eye in two parts — eighths, which a half float holds exactly to 256, and what is left over,
// which it then holds to a few hundred-thousandths. Nothing there: 0 far.
float4 folded_far(float3 normal, float far_off) {
    const float3 folded = normal / (abs(normal.x) + abs(normal.y) + abs(normal.z));
    float2 on_square = folded.xy;
    if (folded.z < 0) on_square = (1.0 - abs(folded.yx)) * float2(folded.x >= 0 ? 1 : -1, folded.y >= 0 ? 1 : -1);
    const float far = min(far_off, 250.0);
    const float eighths = floor(far * 8.0) * 0.125;
    return float4(on_square, eighths, far - eighths);
}
[shader("fragment")]
float4 surface_fs(VOut point, bool front : SV_IsFrontFace) : SV_Target {
    const float2 right = ddx(placed(who.whole, point.uv)), down = ddy(placed(who.whole, point.uv));
    const float3 to_eye = who.eye.xyz - point.place;
    if (left_out(who.whole, who.eye.w, point.clip.z, point.hides, point.uv, front, right, down)) discard;
    float3 normal = normalize(point.normal);
    if (dot(normal, to_eye) < 0) normal = -normal;  // seen from behind (a surface of both sides): it faces the eye
    return folded_far(normal, length(to_eye));
}

// The far side of a solid that lets light through (mrender.mesh's `Material::thickness`), where a ray bent into
// it leaves (Wyman's image-space refraction, 2005): only the faces turned away from the eye, the nearest of them
// at each pixel, their normal as the mesh says it (out of the solid) and how far from the eye, as `surface_fs`.
[shader("fragment")]
float4 solid_fs(VOut point, bool front : SV_IsFrontFace) : SV_Target {
    const float3 to_eye = who.eye.xyz - point.place;
    if (!turned_away(who.whole, front)) discard;
    if (abs(who.eye.w) < 1.5 && (point.clip.z - 0.5) * who.eye.w > 0) discard;
    return folded_far(normalize(point.normal), length(to_eye));
}

// How deep what stops the eye is, as a picture a later pass reads (the depth target itself is not read): the
// pass's own depth at the pixel. Nothing there: what the picture was cleared to.
[shader("fragment")]
float4 deep_fs(VOut point, bool front : SV_IsFrontFace) : SV_Target {
    const float2 right = ddx(placed(who.whole, point.uv)), down = ddy(placed(who.whole, point.uv));
    if (left_out(who.whole, who.eye.w, point.clip.z, point.hides, point.uv, front, right, down)) discard;
    return float4(point.clip.z, 0, 0, 1);
}

// The same as the reference's depth, for a picture read back (`Pass::record_depth`): where the pass makes the far cut
// itself it keeps the half of the depth's range on the eye's side of it (`FarCut`), so the depth as the projection gives
// it is twice the pass's (less 1 where the nearest is at 1). Nothing there: what the picture was cleared to.
[shader("fragment")]
float4 depth_fs(VOut point, bool front : SV_IsFrontFace) : SV_Target {
    const float2 right = ddx(placed(who.whole, point.uv)), down = ddy(placed(who.whole, point.uv));
    if (left_out(who.whole, who.eye.w, point.clip.z, point.hides, point.uv, front, right, down)) discard;
    return float4(abs(who.eye.w) > 1.5 ? point.clip.z : 2.0 * point.clip.z - (who.eye.w < 0 ? 1.0 : 0.0), 0, 0, 1);
}
