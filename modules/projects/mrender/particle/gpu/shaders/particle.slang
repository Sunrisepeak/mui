// Particles over a frame's light (mrender.particle's reference on a device): each an instance as its batch holds it, known at
// one moment or at the three of a stretch. The vertices find where it is at the instant drawn, how it is laid along its way
// since the one before, and a square about all of that; a pixel does what the reference's does: of those the particle is
// laid as, each that reaches it — its shape a round spot, or the batch's picture, at the place where the eye's way through
// the pixel meets its square; a small one laid by area (the reference's `Grain`) — faded by how near it is to the surface
// behind it (the mesh pass's `record_surface`: how far from the eye, 0 where nothing is).

float4 of(float4 rows[4], float4 at) { return float4(dot(rows[0], at), dot(rows[1], at), dot(rows[2], at), dot(rows[3], at)); }

// The reference's `grain_of`: of a particle whose middle is at `middle` in the eye's space, `half_side` wide each way.
struct Grain {
    float2 at;       // its middle on the picture, in pixels
    float radius;    // from its middle to its square's edge, in pixels
    float half_side; // the laid square's, in pixels
    float cover;     // how much a pixel the laid square covers whole takes
    float spot;      // how much of it is its shape looked at by the pixels' middles; the rest is laid
};
Grain grain_of(float4 projection[4], float2 frame, float4 rule, float3 middle, float half_side) {
    Grain made;
    made.at = float2(0, 0), made.radius = 0, made.half_side = 0, made.cover = 0, made.spot = 1;
    const float4 centre = of(projection, float4(middle, 1)), side = of(projection, float4(middle.x + half_side, middle.yz, 1));
    if (!(centre.w > 0) || !(side.w > 0)) return made;
    made.at = float2((centre.x / centre.w * 0.5 + 0.5) * frame.x, (0.5 - centre.y / centre.w * 0.5) * frame.y);
    made.radius = abs((side.x / side.w * 0.5 + 0.5) * frame.x - made.at.x);
    const float past = clamp((made.radius - rule.z) / (rule.w - rule.z), 0.0, 1.0);
    made.spot = past * past * (3 - 2 * past);
    if (made.spot >= 1) return made;
    const float area = rule.x * 4 * made.radius * made.radius, across = max(sqrt(area), 1.0);
    made.half_side = across / 2, made.cover = area / (across * across);
    return made;
}

struct VIn {
    // In the middle of the stretch — or all there is of it —, where the stretch begins and where it ends:
    float3 at : TEXCOORD0;      // its middle, in the world
    float size : TEXCOORD1;     // across, in the world's units
    float4 colour : TEXCOORD2;  // its light; w: how much it hides
    float turn : TEXCOORD3;     // radians about the way to the eye
    float3 first_at : TEXCOORD4;
    float first_size : TEXCOORD5;
    float4 first_colour : TEXCOORD6;
    float first_turn : TEXCOORD7;
    float3 last_at : TEXCOORD8;
    float last_size : TEXCOORD9;
    float4 last_colour : TEXCOORD10;
    float last_turn : TEXCOORD11;
};
struct VOut {
    float4 clip : SV_Position;
    nointerpolation float4 now : TEXCOORD0;     // its middle in the eye's space; half its width
    nointerpolation float4 way : TEXCOORD1;     // its way in the instant, there; how many it is laid as along it
    nointerpolation float4 colour : TEXCOORD2;  // the light of each; w: how much each hides
    nointerpolation float2 turned : TEXCOORD3;  // its turn's cosine and sine
};
struct Seen {
    float4 view[4], view_before[4], projection[4];  // rows
    float4 frame;                                   // its width and height in pixels; pixels a unit takes at a distance of 1, up and across
    float4 shape;                                   // how much of its square the batch's shape covers; 1: a picture's; `spot_from`, `spot_whole`
    float4 moment;                                  // where in the stretch the instant is, and the one before it; `laid_apart`, `put_there`
};
[[vk::binding(0, 1)]] ConstantBuffer<Seen> seen : register(b0, space1);

// The reference's `at_of`: how far it is from one it is known at to the next, and whether it was put there in either half;
// then its place.
float2 part_at(VIn one, float at) {
    const float off = -of(seen.view, float4(one.at, 1)).z, put = off > 0 ? seen.moment.w * seen.frame.x / seen.frame.z * off : 1e30;
    const float before = length(one.at - one.first_at), after = length(one.last_at - one.at);
    const bool at_once = before > put ? after * 4 < before : (after > put && before * 4 < after), begun = at < 0.5;
    const float part = begun ? at * 2 : at * 2 - 1;
    return float2(at_once && begun == (before > after) ? (part < 0.5 ? 0.0 : 1.0) : part, at_once ? 1.0 : 0.0);
}
float3 place_at(VIn one, float at, float2 known) {
    const bool begun = at < 0.5;
    const float3 from = begun ? one.first_at : one.at, to = begun ? one.at : one.last_at;
    const float part = known.x;
    const float3 bend = one.first_at + one.last_at - one.at * 2;
    const float gone = length(one.at - one.first_at) + length(one.last_at - one.at), bent = length(bend);
    const float whole = gone > 0 && known.y < 0.5 ? 1 - bent * bent / (gone * gone) : 0;
    return from + (to - from) * part - bend * (part * (1 - part) * 0.5 * whole);
}

// The reference's `laid_along`: how many, and their way.
float4 laid_along(float3 now, float3 then, float size) {
    if (!(now.z < 0) || !(then.z < 0)) return float4(0, 0, 0, 1);
    const float gone = seen.frame.z * length(now.xy / -now.z - then.xy / -then.z);
    if (!(gone < seen.frame.x * seen.moment.w)) return float4(0, 0, 0, 1);
    const float count = ceil(gone / max(1.0, seen.moment.z * size * seen.frame.z / -now.z));
    return count > 1 ? float4(now - then, count) : float4(0, 0, 0, 1);
}

[shader("vertex")]
VOut particle_vs(VIn one, uint corner : SV_VertexID) {
    static const float2 corners[6] = { float2(-1, -1), float2(1, -1), float2(1, 1), float2(-1, -1), float2(1, 1), float2(-1, 1) };
    VOut made;
    made.clip = float4(2, 2, 2, 1);  // off the picture, unless there is something of it in front of the eye
    const float at = seen.moment.x;
    const float2 known = part_at(one, at);
    const float part = known.x;
    const bool begun = at < 0.5;
    const float size = lerp(begun ? one.first_size : one.size, begun ? one.size : one.last_size, part);
    const float turn = lerp(begun ? one.first_turn : one.turn, begun ? one.turn : one.last_turn, part);
    const float4 colour = lerp(begun ? one.first_colour : one.colour, begun ? one.colour : one.last_colour, part);
    const float3 now = of(seen.view, float4(place_at(one, at, known), 1)).xyz;
    made.now = float4(now, size * 0.5);
    made.way = laid_along(now, of(seen.view_before, float4(place_at(one, seen.moment.y, part_at(one, seen.moment.y)), 1)).xyz, size);
    made.colour = colour / made.way.w;
    made.turned = float2(cos(turn), sin(turn));
    // From the first of them to the last, as much of that as is in front of the eye.
    float low = 0.5 / made.way.w - 0.5, high = -low;
    if (made.way.z > 0) high = min(high, (-1e-4 - now.z) / made.way.z);
    if (made.way.z < 0) low = max(low, (-1e-4 - now.z) / made.way.z);
    const float3 one_end = now + made.way.xyz * low, other_end = now + made.way.xyz * high;
    if (!(size > 0) || !(one_end.z < 0) || !(other_end.z < 0) || low > high) return made;
    const Grain begins = grain_of(seen.projection, seen.frame.xy, seen.shape, one_end, size * 0.5), ends = grain_of(seen.projection, seen.frame.xy, seen.shape, other_end, size * 0.5);
    // A square about them, along their way: of one alone, its own, turned as it is; laid by area, upright.
    const float widest = max(seen.frame.z, seen.frame.w) * size * 0.5 / min(-one_end.z, -other_end.z);
    const float laid = max(begins.half_side, ends.half_side) + 0.51;
    const float2 went = ends.at - begins.at;
    float2 along = float2(1, 0);
    float about;
    if (made.way.w > 1 && dot(went, went) > 1e-6) along = normalize(went), about = max(widest, laid) * 1.4143;
    else if (begins.spot >= 1) along = float2(made.turned.x, -made.turned.y), about = widest;
    else about = max(begins.spot > 0 ? widest * (seen.shape.y > 0.5 ? 1.4143 : 1.0) : 0.0, laid);
    const float2 to = corners[corner];
    const float2 pixel = (to.x < 0 ? begins.at : ends.at) + along * (to.x * about) + float2(-along.y, along.x) * (to.y * about);
    made.clip = float4(pixel.x / seen.frame.x * 2 - 1, 1 - pixel.y / seen.frame.y * 2, 0.5, 1);
    return made;
}

struct Batch {
    float4 projection[4], inverse[4];  // rows
    float4 frame;    // its width and height in pixels; how near a surface it fades from (`soft`); 1: laid over, 0: added
    float4 picture;  // 1: the batch has a picture; its sizes; its width in texels; pixels a unit takes at a distance of 1
    float4 whole;    // the shape's light over its square (the reference's `whole_of`); —
    float4 rule;     // `Seen::shape`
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

// Which of those a particle is laid as reach the pixel: about where their way passes nearest it, as many each side as a
// square's reach takes.
int2 reaching(VOut point, float2 pixel) {
    const int count = int(point.way.w + 0.5);
    if (count == 1) return int2(0, 0);
    // The way on the picture, times how far off each place of it is: straight there.
    const float4 middle = of(batch.projection, float4(point.now.xyz, 1)), way = of(batch.projection, float4(point.way.xyz, 0));
    const float2 half_frame = batch.frame.xy * 0.5;
    const float2 from = float2(middle.x + middle.w, middle.w - middle.y) * half_frame, goes = float2(way.x + way.w, way.w - way.y) * half_frame;
    const float2 along = normalize(goes * middle.w - from * way.w);  // which way it goes there
    const float over = dot(along, goes) - dot(along, pixel) * way.w;
    if (!(abs(over) > 1e-9)) return int2(0, count - 1);
    const float place = clamp((dot(along, pixel) * middle.w - dot(along, from)) / over, -0.5, 0.5);
    const float3 here = point.now.xyz + point.way.xyz * place;
    const Grain grain = grain_of(batch.projection, batch.frame.xy, batch.rule, here, point.now.w);
    const float off = middle.w + way.w * place, apart = abs(dot(along, goes * middle.w - from * way.w)) / (off * off) / point.way.w;  // pixels from one to the next
    const float reach = (max(grain.spot > 0 ? grain.radius : 0.0, grain.half_side + 0.5) * 1.4143) / max(apart, 1e-3) + 0.1, about = (place + 0.5) * point.way.w - 0.5;
    const int first = max(0, int(ceil(about - reach))), last = min(count - 1, int(floor(about + reach)));
    return int2(first, min(last, first + 15));
}

[shader("fragment")]
float4 particle_fs(VOut point) : SV_Target {
    const float2 pixel = point.clip.xy;
    // The eye's way through the pixel's middle.
    const float4 through = of(batch.inverse, float4(pixel.x / batch.frame.x * 2 - 1, 1 - pixel.y / batch.frame.y * 2, 0.5, 1));
    const float3 along = through.xyz / through.w;
    if (!(along.z < 0)) discard;
    const float long = length(along);
    // How far the surface behind is (`ids.slang`'s folded distance: eighths and what is left; 0: nothing there).
    const float4 surface = surface_map.SampleLevel(pixel / batch.frame.xy, 0);
    const float behind = surface.z + surface.w;
    float3 light = float3(0, 0, 0);
    float hidden = 0;
    bool any = false;
    const int2 which = reaching(point, pixel);
    for (int each = which.x; each <= which.y; ++each) {
        const float3 middle = point.now.xyz + point.way.xyz * ((float(each) + 0.5) / point.way.w - 0.5);
        if (!(middle.z < 0)) continue;
        // Where the eye's way meets its square, in the square's own measure, turned back.
        const float reach = middle.z / along.z;
        const float2 off = along.xy * reach - middle.xy;
        const float2 square = float2(off.x * point.turned.x + off.y * point.turned.y, off.y * point.turned.x - off.x * point.turned.y) / point.now.w;
        const Grain grain = grain_of(batch.projection, batch.frame.xy, batch.rule, middle, point.now.w);
        // What its shape gives (times its cover) and how much of it is there: looked at here, and, a small one, laid.
        float3 shape = float3(0, 0, 0);
        float cover = 0;
        if (grain.spot > 0 && abs(square.x) <= 1 && abs(square.y) <= 1) {
            if (batch.picture.x > 0.5) {
                const float across = 2 * point.now.w * batch.picture.w / -middle.z;
                const float4 at_it = picture_map.SampleLevel(float2((square.x + 1) * 0.5, (1 - square.y) * 0.5), level_of(across > 0 ? batch.picture.z / across : 1.0, batch.picture.y));
                shape = at_it.rgb * grain.spot, cover = at_it.a * grain.spot;
            } else {
                cover = spot(square) * grain.spot;
                shape = float3(cover, cover, cover);
            }
        }
        if (grain.spot < 1) {
            const float2 across = max(min(grain.at + grain.half_side, pixel + 0.5) - max(grain.at - grain.half_side, pixel - 0.5), 0.0);
            const float laid = grain.cover * across.x * across.y * (1 - grain.spot);
            shape += batch.whole.rgb * laid, cover += laid;
        }
        if (!(cover > 0)) continue;
        float fade = 1;
        if (behind > 0) {
            const float gap = behind - long * reach;
            fade = batch.frame.z > 0 ? clamp(gap / batch.frame.z, 0.0, 1.0) : (gap > 0 ? 1.0 : 0.0);
        }
        if (!(fade > 0)) continue;
        any = true;
        const float3 given = point.colour.rgb * shape * fade;
        if (batch.frame.w > 0.5) {
            const float hides = clamp(point.colour.a * cover * fade, 0.0, 1.0);
            light = light * (1 - hides) + given * point.colour.a, hidden = hidden + hides - hidden * hides;
        } else {
            light += given;
        }
    }
    if (!any) discard;
    return float4(light, hidden);
}
