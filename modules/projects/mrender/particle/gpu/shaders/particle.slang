// Particles over a frame's light (mrender.particle's reference on a device): each an instance, as its batch holds it, made
// here a square facing the eye — its shape a round spot, or the batch's picture, read at the pixel's place on the square, a
// small one laid by area (the reference's `Grain`) — faded by how near it is, along the eye's ray, to the surface behind it
// (the mesh pass's `record_surface`: how far from the eye, 0 where nothing is).
struct VIn {
    float3 at : TEXCOORD0;      // its middle, in the world
    float size : TEXCOORD1;     // across, in the world's units
    float4 colour : TEXCOORD2;  // its light; w: how much it hides
    float turn : TEXCOORD3;     // radians about the way to the eye
};
struct VOut {
    float4 clip : SV_Position;
    float3 eye : TEXCOORD0;     // in the eye's space
    float2 square : TEXCOORD1;  // the place on its square: −1 … 1 each way, u right, v up
    float4 colour : TEXCOORD2;
    float footprint : TEXCOORD3;              // a picture's texels a pixel covers
    nointerpolation float4 grain : TEXCOORD4;  // a small one's laying: its middle, its square's half side, its cover
    nointerpolation float spot : TEXCOORD5;    // how much of it is its shape looked at by the pixels' middles
};
struct Seen {
    float4 view[4], projection[4];  // rows
    float4 frame;                   // its width and height in pixels; pixels a unit takes at a distance of 1; —
    float4 shape;                   // how much of its square the batch's shape covers; its picture's width (0: none); from and to: `spot_from`, `spot_whole`
};
[[vk::binding(0, 1)]] ConstantBuffer<Seen> seen : register(b0, space1);

float4 of(float4 rows[4], float4 at) { return float4(dot(rows[0], at), dot(rows[1], at), dot(rows[2], at), dot(rows[3], at)); }

[shader("vertex")]
VOut particle_vs(VIn one, uint corner : SV_VertexID) {
    static const float2 corners[6] = { float2(-1, -1), float2(1, -1), float2(1, 1), float2(-1, -1), float2(1, 1), float2(-1, 1) };
    VOut made;
    made.clip = float4(2, 2, 2, 1), made.eye = float3(0, 0, 0), made.square = float2(0, 0), made.colour = one.colour;
    made.footprint = 1, made.grain = float4(0, 0, 0, 0), made.spot = 1;
    const float3 middle = of(seen.view, float4(one.at, 1)).xyz;
    if (!(middle.z < 0) || !(one.size > 0)) return made;  // behind the eye, or nothing of it: off the picture
    const float half_side = one.size * 0.5;
    // The reference's `grain_of`.
    const float4 centre = of(seen.projection, float4(middle, 1)), side = of(seen.projection, float4(middle.x + half_side, middle.yz, 1));
    float radius = 0;
    if (centre.w > 0 && side.w > 0) {
        const float x = (centre.x / centre.w * 0.5 + 0.5) * seen.frame.x, y = (0.5 - centre.y / centre.w * 0.5) * seen.frame.y;
        radius = abs((side.x / side.w * 0.5 + 0.5) * seen.frame.x - x);
        const float past = clamp((radius - seen.shape.z) / (seen.shape.w - seen.shape.z), 0.0, 1.0);
        made.spot = past * past * (3 - 2 * past);
        made.grain.xy = float2(x, y);
        if (made.spot < 1) {
            const float area = seen.shape.x * 4 * radius * radius, across = max(sqrt(area), 1.0);
            made.grain.zw = float2(across / 2, area / (across * across));
        }
    }
    // Its square in the eye's space, turned; laid by area, a square upright on the picture that holds every pixel it covers
    // any of (and the turned square's, while some of its shape is looked at).
    const float2 out_to = corners[corner];
    const float cos_turn = cos(one.turn), sin_turn = sin(one.turn);
    float2 from_middle;
    if (made.spot < 1 && radius > 0) {
        const float wide = max(made.spot > 0 ? radius * 1.4143 : 0.0, made.grain.z + 0.51) * (half_side / radius);
        from_middle = out_to * wide;
        made.square = float2(from_middle.x * cos_turn + from_middle.y * sin_turn, from_middle.y * cos_turn - from_middle.x * sin_turn) / half_side;
    } else {
        from_middle = float2(out_to.x * cos_turn - out_to.y * sin_turn, out_to.x * sin_turn + out_to.y * cos_turn) * half_side;
        made.square = out_to;
    }
    made.eye = float3(middle.xy + from_middle, middle.z);
    made.clip = of(seen.projection, float4(made.eye, 1));
    // The reference's: texels of the picture a pixel covers, its width over the particle's width in pixels.
    const float across_pixels = 2 * half_side * seen.frame.z / -middle.z;
    if (seen.shape.y > 0 && across_pixels > 0) made.footprint = seen.shape.y / across_pixels;
    return made;
}

struct Batch {
    float4 frame;    // its width and height in pixels; how near a surface it fades from (`soft`); 1: laid over, 0: added
    float4 picture;  // 1: the batch has a picture; its sizes; —; —
    float4 whole;    // the shape's light over its square (the reference's `whole_of`); —
};
[[vk::binding(0, 2)]] Sampler2D surface_map : register(t0, space2) : register(s0, space2);
// Light times cover, and cover; a level a size (`mrender.mesh.gpu`'s `picture_on`).
[[vk::binding(1, 2)]] Sampler2D picture_map : register(t1, space2) : register(s1, space2);
[[vk::binding(0, 3)]] ConstantBuffer<Batch> batch : register(b0, space3);

// The reference's round spot: whole to half its radius, then smoothly down to nothing at its edge.
float spot(float2 at) {
    const float radius = sqrt(at.x * at.x + at.y * at.y);
    if (radius >= 1) return 0;
    if (radius <= 0.5) return 1;
    const float edge = (radius - 0.5) * 2;
    return 1 - edge * edge * (3 - 2 * edge);
}

// The reference's size for a footprint (`Texture::seen_at`): the size whose texels are a pixel across or just
// under, and toward the next by how far the footprint is past it — straight in the footprint, not in its log.
float level_of(float footprint, float sizes) {
    float covers = max(footprint, 1.0);
    float size = 0;
    while (covers >= 2 && size + 1 < sizes) covers *= 0.5, size += 1;
    return size + (size + 1 < sizes ? covers - 1 : 0);
}

[shader("fragment")]
float4 particle_fs(VOut point) : SV_Target {
    // What its shape gives (times its cover) and how much of it is there: looked at here, and, a small one, laid.
    float3 shape = float3(0, 0, 0);
    float cover = 0;
    if (point.spot > 0 && abs(point.square.x) <= 1 && abs(point.square.y) <= 1) {
        if (batch.picture.x > 0.5) {
            const float4 at_it = picture_map.SampleLevel(float2((point.square.x + 1) * 0.5, (1 - point.square.y) * 0.5), level_of(point.footprint, batch.picture.y));
            shape = at_it.rgb * point.spot, cover = at_it.a * point.spot;
        } else {
            cover = spot(point.square) * point.spot;
            shape = float3(cover, cover, cover);
        }
    }
    if (point.spot < 1) {
        const float2 middle = point.grain.xy, at = point.clip.xy;
        const float2 across = max(min(middle + point.grain.z, at + 0.5) - max(middle - point.grain.z, at - 0.5), 0.0);
        const float laid = point.grain.w * across.x * across.y * (1 - point.spot);
        shape += batch.whole.rgb * laid, cover += laid;
    }
    if (!(cover > 0)) discard;
    // How far the surface behind is (`ids.slang`'s folded distance: eighths and what is left; 0: nothing there).
    const float4 surface = surface_map.SampleLevel(point.clip.xy / batch.frame.xy, 0);
    const float behind = surface.z + surface.w;
    float fade = 1;
    if (behind > 0) {
        const float gap = behind - length(point.eye);
        fade = batch.frame.z > 0 ? clamp(gap / batch.frame.z, 0.0, 1.0) : (gap > 0 ? 1.0 : 0.0);
    }
    if (!(fade > 0)) discard;
    const float3 given = point.colour.rgb * shape * fade;
    if (batch.frame.w > 0.5) {
        const float hides = clamp(point.colour.a * cover * fade, 0.0, 1.0);
        return float4(given * point.colour.a, hides);
    }
    return float4(given, 0);
}
