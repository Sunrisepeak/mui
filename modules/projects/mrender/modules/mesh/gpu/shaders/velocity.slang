// How far each pixel's point of the surface moved on the screen since the last frame (mrender.mesh's
// `Targets::velocity`): the corner through this frame's view and through the last frame's, and at each pixel
// the difference of the two places — the frame's jitter taken out, since it is not a movement.
#define OMUI_MOVED 1
#include "lib/corners.slang"
#include "lib/whole.slang"

struct VOut {
    float4 clip : SV_Position;
    float3 place : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float4 before : TEXCOORD2;  // where the corner was a frame ago, in that frame's clip space
    float4 uv : TEXCOORD3;  // by the mesh's first set of texture coordinates, and by its second
    float  hides : TEXCOORD4;  // the mesh's own colour's fourth
    float  shifted : TEXCOORD5;  // 1: the corner was elsewhere in the mesh a frame ago (0 over a triangle none of whose was)
};
[shader("vertex")]
VOut velocity_vs(VIn corner) {
    VOut made;
    made.clip = clip_of(corner.position);
    made.place = place_of(corner.position);
    made.normal = normal_of(corner.normal);
    const float4 was = float4(corner.was, 1);
    made.before = float4(dot(draw.before[0], was), dot(draw.before[1], was), dot(draw.before[2], was), dot(draw.before[3], was));
    made.uv = float4(corner.uv, corner.second), made.hides = corner.colour.a;
    made.shifted = any(corner.was != corner.position) ? 1.0 : 0.0;
    return made;
}

struct Moved {
    float4 eye;          // w: 1 or −1 — a pixel whose depth is past the half that way is beyond the view's far cut; 2 or −2: there is no cut to make here
    float4 size_jitter;  // xy: the picture's width and height; zw: this frame's jitter, in pixels
    float4 still;        // x: over 0.5 — this thing and the view are where they were: exactly 0 where the mesh's corners are too
    Whole  whole;
};
[[vk::binding(0, 3)]] ConstantBuffer<Moved> moved : register(b0, space3);

// The pixel's point stood still: its thing, the view and its triangle's corners are where they were — said, not
// worked out, which a device's snapping of corners would leave a part of its subpixel step from 0. Or it has no
// place in the last frame's view.
bool stood(VOut point) { return (moved.still.x > 0.5 && point.shifted == 0) || !(point.before.w > 0); }

[shader("fragment")]
float4 velocity_fs(VOut point, bool front : SV_IsFrontFace) : SV_Target {
    const float2 right = ddx(placed(moved.whole, point.uv)), down = ddy(placed(moved.whole, point.uv));
    if (left_out(moved.whole, moved.eye.w, point.clip.z, point.hides, point.uv, front, right, down)) discard;
    if (stood(point)) return float4(0, 0, 0, 1);
    const float2 was = float2(point.before.x / point.before.w * 0.5 + 0.5, 0.5 - point.before.y / point.before.w * 0.5) * moved.size_jitter.xy;
    return float4(point.clip.xy - moved.size_jitter.zw - was, 0, 1);
}

// Both pictures of one drawing of the scene, where a pass has two colour targets: how far the pixel's point
// moved, and who drew it (`still.y`: the draw's instance and one more, a number a float holds exactly) —
// what velocity_fs and ids.slang's who_fs each write.
struct MovedAndWho {
    float4 velocity : SV_Target0;
    float4 who : SV_Target1;
};
[shader("fragment")]
MovedAndWho velocity_who_fs(VOut point, bool front : SV_IsFrontFace) {
    const float2 right = ddx(placed(moved.whole, point.uv)), down = ddy(placed(moved.whole, point.uv));
    if (left_out(moved.whole, moved.eye.w, point.clip.z, point.hides, point.uv, front, right, down)) discard;
    MovedAndWho made;
    made.who = float4(moved.still.y, 0, 0, 1);
    made.velocity = float4(0, 0, 0, 1);
    if (!stood(point)) {
        const float2 was = float2(point.before.x / point.before.w * 0.5 + 0.5, 0.5 - point.before.y / point.before.w * 0.5) * moved.size_jitter.xy;
        made.velocity = float4(point.clip.xy - moved.size_jitter.zw - was, 0, 1);
    }
    return made;
}
