// The sun's view of the scene, for shadows: each caster's corners through the light's own projection, and for
// each texel how far from the light the nearest thing is (0 … 1 across the map's depth), in a float target the
// mesh pass then reads.
#include "lib/whole.slang"

struct VIn {
    float3 position : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float2 uv : TEXCOORD2;
    float4 tangent : TEXCOORD3;  // not read here; declared so the inputs after it keep their places (Slang numbers them in order)
    float2 second : TEXCOORD4;  // the mesh's second set of texture coordinates
    float4 colour : TEXCOORD5;  // the mesh's own at the corner: its fourth is what it hides
};
// What a corner carries to its texel, the same for both views (a file's vertex entries link with its fragment
// entries on the Web: one shape between the stages): xyz where it is in the world (a lamp's view asks), w how
// far from the light's plane (the sun's).
struct VOut {
    float4 clip : SV_Position;
    float4 seen : TEXCOORD0;
    float4 uv : TEXCOORD1;  // by the mesh's first set of texture coordinates, and by its second
    float  hides : TEXCOORD2;  // the mesh's own colour's fourth
};
struct Draw {
    float4 to_clip[4];   // rows: the corner to the light's clip space
    float4 to_world[3];  // rows (a lamp's view asks where a point is)
    float4 normals[3];
};
[[vk::binding(0, 1)]] ConstantBuffer<Draw> draw : register(b0, space1);

[shader("vertex")]
VOut shadow_vs(VIn corner) {
    const float4 at = float4(corner.position, 1);
    VOut made;
    made.clip = float4(dot(draw.to_clip[0], at), dot(draw.to_clip[1], at), dot(draw.to_clip[2], at), dot(draw.to_clip[3], at));
    made.seen = float4(0, 0, 0, made.clip.z);
    made.uv = float4(corner.uv, corner.second), made.hides = corner.colour.a;
    return made;
}

// What casts: where the caster's material cuts its surface out (mrender.mesh's `Material::cutout`) it casts
// nothing — its opacity, by its picture's cover at the place between the four texels of its finest size, as the
// reference's ray asks it (`Texture::cover_at`).
struct Casting {
    float4 at_range;  // a lamp's view: where the lamp is; w: how far it reaches
    Whole  whole;     // the caster's material, as the passes that draw no colour ask it (its cut and how its picture lies)
};
[[vk::binding(0, 3)]] ConstantBuffer<Casting> casting : register(b0, space3);

bool cut_out(float4 uv, float own) {
    if (!(casting.whole.cut.x > 0)) return false;
    const float cover = casting.whole.picture.z > 0.5 ? picture_map.SampleLevel(placed(casting.whole, uv), 0).a : 1.0;
    return cut_away(casting.whole, own, cover);
}

[shader("fragment")]
float4 shadow_fs(VOut point) : SV_Target {
    if (cut_out(point.uv, point.hides)) discard;
    return float4(point.seen.w, 0, 0, 1);
}

// A lamp's or a spot's view, one of six faces about it: the same corners through the face's projection, and for
// each texel how far from the lamp the nearest thing is, as a share of the lamp's reach.
[shader("vertex")]
VOut lamp_vs(VIn corner) {
    const float4 at = float4(corner.position, 1);
    VOut made;
    made.clip = float4(dot(draw.to_clip[0], at), dot(draw.to_clip[1], at), dot(draw.to_clip[2], at), dot(draw.to_clip[3], at));
    made.seen = float4(dot(draw.to_world[0], at), dot(draw.to_world[1], at), dot(draw.to_world[2], at), 0);
    made.uv = float4(corner.uv, corner.second), made.hides = corner.colour.a;
    return made;
}

[shader("fragment")]
float4 lamp_fs(VOut point) : SV_Target {
    if (cut_out(point.uv, point.hides)) discard;
    return float4(length(point.seen.xyz - casting.at_range.xyz) / casting.at_range.w, 0, 0, 1);
}
