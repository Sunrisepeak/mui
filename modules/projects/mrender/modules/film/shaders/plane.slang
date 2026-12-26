// A plane laid over a frame's light as light (mrender.film's `Plane`; reference.cpp is the reference). Texels are read at their middles, one for
// one; pixels count from the picture's top left, y down.
struct VOut {
    float4 clip : SV_Position;
};

// The whole picture: one triangle about it.
[shader("vertex")]
VOut cover_vs(uint corner : SV_VertexID) {
    VOut made;
    made.clip = float4(corner == 1 ? 3.0 : -1.0, corner == 2 ? 3.0 : -1.0, 0.5, 1);
    return made;
}

static const int most_lamps = 64;  // passes.cppm's
struct Plane {
    float4 size;                // xy: one over the picture's width and height; z: what it gives off beside what it shows; w: how many lamps
    float4 place[most_lamps];   // xy: a lamp's middle, pixels; z: how far it reaches; w: —
    float4 colour[most_lamps];
};
[[vk::binding(0, 3)]] ConstantBuffer<Plane> plane : register(b0, space3);
[[vk::binding(0, 2)]] Sampler2D over : register(t0, space2) : register(s0, space2);

float light_of(float shown) { return shown <= 0.04045 ? shown / 12.92 : pow((shown + 0.055) / 1.055, 2.4); }
// A part of a premultiplied texel (0 … 255) as light: its own colour, over what cover it has. Light added (an emitter's) may
// be more than its cover.
float part_of(float part, float cover) {
    if (cover < 0.5) return light_of(part / 255);
    return light_of(min(255.0, floor((part * 255 + floor(cover / 2)) / cover)) / 255) * max(cover, part) / 255;
}

[shader("fragment")]
float4 laid_fs(VOut point) : SV_Target {
    const float4 texel = round(over.SampleLevel(point.clip.xy * plane.size.xy, 0) * 255);
    if (all(texel == 0)) return float4(0, 0, 0, 0);
    float3 drawn = float3(part_of(texel.r, texel.a), part_of(texel.g, texel.a), part_of(texel.b, texel.a)) * (1 + plane.size.z);
    for (int lamp = 0; lamp < int(plane.size.w); ++lamp) {
        const float2 apart = point.clip.xy - plane.place[lamp].xy;
        const float left = 1 - dot(apart, apart) / (plane.place[lamp].z * plane.place[lamp].z);
        if (left <= 0) continue;
        const float3 falls = plane.colour[lamp].rgb * (left * left);
        drawn *= (1 + falls) / (1 + 0.8 * max(falls.r, max(falls.g, falls.b)));
    }
    return float4(drawn, texel.a / 255);
}
