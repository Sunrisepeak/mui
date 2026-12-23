// Rays on the device (D-428): the trees the reference is given (`mlibs.geom`'s Bvh, `Pass::cast`), walked in the
// fragment — shadows of a light, balls of it among them, and what a smooth surface shows of the rest. The rules are
// the reference's (mrender.mesh): the same rays asked, spread the same way, from the same random sequence.
// Included by mesh.slang where OMUI_RAYS is defined.

// (Words where a number that is not a float's goes with them: a float holding a small whole number's bits is one a
// device may round to 0.)
// Two uint4 a node: its box's low corner (as bits) and `first`; its high corner and `count`. A leaf (count > 0)
// holds the triangles `first … first + count` of its mesh, else its children are nodes `first` and `first + 1`.
// (Both counted within the mesh: a thing says where its mesh's begin.)
[[vk::binding(16, 2)]] StructuredBuffer<uint4> ray_nodes : register(t16, space2);
// Three a triangle, in the tree's order: its first corner and (as bits) its number in the mesh; its two edges.
[[vk::binding(17, 2)]] StructuredBuffer<uint4> ray_tris : register(t17, space2);
// Nine a triangle, in the same order: each corner's normal and first coordinate u; its v and second coordinates;
// its colour.
[[vk::binding(18, 2)]] StructuredBuffer<float4> ray_attrs : register(t18, space2);
// What casts, ten a thing: the world to its mesh (three rows), its mesh to the world (three rows), its box in the
// world (low and, as bits, where its mesh's nodes begin; high and where its triangles do), its material's colour and
// cut, what it gives off and whether no light changes it.
[[vk::binding(19, 2)]] StructuredBuffer<uint4> ray_things : register(t19, space2);
static const int thing_size = 10;
float4 thing_row(int thing, int row) { return asfloat(ray_things[thing * thing_size + row]); }
float3 node_low(uint node) { return asfloat(ray_nodes[node * 2].xyz); }
float3 node_high(uint node) { return asfloat(ray_nodes[node * 2 + 1].xyz); }
float3 corner_of(uint triangle, int part) { return asfloat(ray_tris[triangle * 3 + part].xyz); }

// The pixel being shaded: what its own rays are drawn from.
static uint2 ray_pixel;
// Where a ray from the surface starts beside the reference's offset along its normal.
float3 leaving(float3 place, float3 normal) { return place + normal * surface.ball_rule.w; }

// splitmix64 (mlibs.math), in two words: low, high.
uint2 add64(uint2 a, uint2 b) {
    const uint low = a.x + b.x;
    return uint2(low, a.y + b.y + (low < a.x ? 1u : 0u));
}
uint2 wide32(uint a, uint b) {
    const uint al = a & 0xffffu, ah = a >> 16, bl = b & 0xffffu, bh = b >> 16;
    const uint ll = al * bl, lh = al * bh, hl = ah * bl, hh = ah * bh;
    const uint middle = (ll >> 16) + (lh & 0xffffu) + (hl & 0xffffu);
    return uint2((middle << 16) | (ll & 0xffffu), hh + (lh >> 16) + (hl >> 16) + (middle >> 16));
}
uint2 mul64(uint2 a, uint2 b) {
    uint2 made = wide32(a.x, b.x);
    made.y += a.x * b.y + a.y * b.x;
    return made;
}
uint2 shr64(uint2 value, uint by) { return uint2((value.x >> by) | (value.y << (32u - by)), value.y >> by); }
uint2 finalize64(uint2 z) {
    z = mul64(z ^ shr64(z, 30u), uint2(0x1ce4e5b9u, 0xbf58476du));
    z = mul64(z ^ shr64(z, 27u), uint2(0x133111ebu, 0x94d049bbu));
    return z ^ shr64(z, 31u);
}
static const uint2 golden64 = uint2(0x7f4a7c15u, 0x9e3779b9u);
uint2 mix64(uint2 x) { return finalize64(add64(x, golden64)); }
float unit24(uint2 bits) { return float(bits.y >> 8) / 16777216.0; }
float next_unit(inout uint2 state) {
    state = add64(state, golden64);
    return unit24(finalize64(state));
}
// Interleaved gradient noise (mrender.mesh's `unevenly`).
float unevenly(int x, int y) { return frac(52.9829189 * frac(0.06711056 * float(x) + 0.00583715 * float(y))); }

// How far along the ray a box is met (never behind where it starts), or −1.
float box_near(float3 from, float3 over, float3 low, float3 high) {
    const float3 one = (low - from) * over, other = (high - from) * over;
    const float3 in = min(one, other), out = max(one, other);
    const float near = max(max(in.x, in.y), max(in.z, 0.0)), far = min(out.x, min(out.y, out.z));
    return near <= far ? near : -1.0;
}
float3 one_over(float3 along) {
    return float3(1.0 / (abs(along.x) > 1e-20 ? along.x : 1e-20), 1.0 / (abs(along.y) > 1e-20 ? along.y : 1e-20), 1.0 / (abs(along.z) > 1e-20 ? along.z : 1e-20));
}
// How far along the ray the triangle `which` is met, from either side (mlibs.geom's `meet`), or −1.
float triangle_at(uint which, float3 from, float3 along) {
    const float3 first = corner_of(which, 0), one = corner_of(which, 1), other = corner_of(which, 2);
    const float3 across = cross(along, other);
    const float volume = dot(one, across);
    if (volume > -1e-12 && volume < 1e-12) return -1.0;
    const float inverse = 1.0 / volume;
    const float3 to = from - first;
    const float u = dot(to, across) * inverse;
    if (u < 0 || u > 1) return -1.0;
    const float3 turn = cross(to, one);
    const float v = dot(along, turn) * inverse;
    if (v < 0 || u + v > 1) return -1.0;
    return dot(other, turn) * inverse;
}

static const int ray_stack = 32;

// Whether the ray meets a triangle of the mesh whose nodes begin at `nodes`, no further than `farthest`.
bool mesh_blocks(uint nodes, uint tris, float3 from, float3 along, float farthest) {
    const float3 over = one_over(along);
    const float root = box_near(from, over, node_low(nodes), node_high(nodes));
    if (root < 0 || root > farthest) return false;
    uint stack[ray_stack];
    int held = 1;
    stack[0] = 0;
    [loop] while (held > 0) {
        const uint node = stack[--held];
        const uint first = ray_nodes[(nodes + node) * 2].w, count = ray_nodes[(nodes + node) * 2 + 1].w;
        if (count > 0) {
            for (uint at = first; at < first + count; ++at) {
                const float distance = triangle_at(tris + at, from, along);
                if (distance >= 0 && distance <= farthest) return true;
            }
            continue;
        }
        const float left = box_near(from, over, node_low(nodes + first), node_high(nodes + first));
        const float right = box_near(from, over, node_low(nodes + first + 1), node_high(nodes + first + 1));
        const bool take_left = left >= 0 && left <= farthest, take_right = right >= 0 && right <= farthest;
        if (held + 2 > ray_stack) continue;
        if (take_left && take_right) {
            const bool left_nearer = left <= right;
            stack[held++] = left_nearer ? first + 1 : first;
            stack[held++] = left_nearer ? first : first + 1;
        } else if (take_left) {
            stack[held++] = first;
        } else if (take_right) {
            stack[held++] = first + 1;
        }
    }
    return false;
}

float3 into_mesh(int thing, float4 value) { return float3(dot(thing_row(thing, 0), value), dot(thing_row(thing, 1), value), dot(thing_row(thing, 2), value)); }

// Whether anything is between `from` and a light `reach` away along `toward` (of length 1).
bool ray_hidden(float3 from, float3 toward, float reach) {
    const float3 over = one_over(toward);
    const int things = int(surface.rays.x);
    [loop] for (int thing = 0; thing < things; ++thing) {
        const uint4 low = ray_things[thing * thing_size + 6], high = ray_things[thing * thing_size + 7];
        const float box = box_near(from, over, asfloat(low.xyz), asfloat(high.xyz));
        if (box < 0 || box > reach) continue;
        const float3 within = into_mesh(thing, float4(from, 1)), along = into_mesh(thing, float4(toward, 0));
        if (mesh_blocks(low.w, high.w, within, along, reach)) return true;
    }
    return false;
}

// Where the square's `at` lands on the disc a ball of radius `radius` at `middle` shows `place` (mrender.mesh's
// `on_ball`: Shirley and Chiu's mapping).
float3 on_ball(float3 middle, float radius, float3 place, float2 at) {
    const float3 to = middle - place;
    const float apart = length(to);
    if (!(apart > 0)) return middle;
    const float3 along = to / apart;
    const float3 aside = normalize(cross(abs(along.y) < 0.9 ? float3(0, 1, 0) : float3(1, 0, 0), along)), other = cross(along, aside);
    const float one = 2 * at.x - 1, two = 2 * at.y - 1;
    float out_ = 0, turn = 0;
    if (one != 0 || two != 0) {
        if (abs(one) > abs(two)) out_ = one, turn = 0.7853981634 * (two / one);
        else out_ = two, turn = 1.5707963268 - 0.7853981634 * (one / two);
    }
    const float3 way = normalize(to + (aside * (out_ * cos(turn)) + other * (out_ * sin(turn))) * radius);
    const float toward = dot(way, to), miss = max(0.0, apart * apart - toward * toward);
    return place + way * max(0.0, toward - sqrt(max(0.0, radius * radius - miss)));
}

// Whether a point of the ball's disc is seen.
bool ball_seen(float3 middle, float radius, float3 lifted, float3 place, float3 normal, float2 at) {
    float3 to = on_ball(middle, radius, place, at) - place;
    if (!(dot(to, normal) > 0)) to = on_ball(middle, radius, place, float2(1, 1) - at) - place;
    const float far = length(to);
    return !(far > 0 && ray_hidden(lifted, to / far, far));
}

// How much of lamp `index` gets past what is between it and a place (mrender.mesh's `seen_of`).
float seen_of(int index, float3 middle, float3 lifted, float3 place, float3 normal, float3 along, float apart, bool closely) {
    const float4 said = surface.lamp_draw[index];
    const float radius = said.z;
    if (!(radius > 0)) return ray_hidden(lifted, along, apart) ? 0.0 : 1.0;
    const int column = int(ray_pixel.x), row = int(ray_pixel.y);
    const float2 draw = float2(frac(unevenly(column, row) + surface.rays_jitter.x + 0.5 + said.x), frac(unevenly(row + 31, column + 17) + surface.rays_jitter.y + 0.5 + said.y));
    if (!closely || radius * surface.ball_rule.x <= apart) return ball_seen(middle, radius, lifted, place, normal, draw) ? 1.0 : 0.0;
    // (The rim's two places are one in `ball_rule.y`: the far one; the near one is as far from the other side.)
    const float side = surface.ball_rule.z * (2 * draw.x - 1), edge = surface.ball_rule.y, other = 1 - edge;
    const float2 rim[4] = { float2(edge, 0.5 + side / 2), float2(0.5 - side / 2, edge), float2(other, 0.5 - side / 2), float2(0.5 + side / 2, other) };
    int round_ = 0;
    for (int which = 0; which < 4; ++which) round_ += ball_seen(middle, radius, lifted, place, normal, rim[which]) ? 1 : 0;
    if (round_ == 0 || round_ == 4) return round_ == 0 ? 0.0 : 1.0;
    int seen = 0;
    for (int which = 0; which < 16; ++which) {
        const float4 pair = surface.ball_places[which / 2];
        const float2 place_of = (which & 1) == 0 ? pair.xy : pair.zw;
        seen += ball_seen(middle, radius, lifted, place, normal, frac(draw + place_of)) ? 1 : 0;
    }
    return float(seen) / 16.0;
}

// What a ray meets first: the thing, the triangle (in the tree's order), how far.
struct RayMet {
    int   thing;
    uint  triangle;
    float distance;
};
RayMet ray_nearest(float3 from, float3 way) {
    RayMet met;
    met.thing = -1, met.triangle = 0, met.distance = 3.4e38;
    const float3 over = one_over(way);
    const int things = int(surface.rays.x);
    [loop] for (int thing = 0; thing < things; ++thing) {
        const uint4 low = ray_things[thing * thing_size + 6], high = ray_things[thing * thing_size + 7];
        const float box = box_near(from, over, asfloat(low.xyz), asfloat(high.xyz));
        if (box < 0 || box > met.distance) continue;
        const float3 within = into_mesh(thing, float4(from, 1)), along = into_mesh(thing, float4(way, 0));
        const uint nodes = low.w, tris = high.w;
        const float3 inside = one_over(along);
        const float root = box_near(within, inside, node_low(nodes), node_high(nodes));
        if (root < 0 || root > met.distance) continue;
        float best = 3.4e38;
        uint best_triangle = 0, best_number = 0;
        bool found = false;
        uint stack[ray_stack];
        float far_of[ray_stack];
        int held = 1;
        stack[0] = 0, far_of[0] = root;
        [loop] while (held > 0) {
            --held;
            if (far_of[held] > min(best, met.distance)) continue;
            const uint node = stack[held];
            const uint first = ray_nodes[(nodes + node) * 2].w, count = ray_nodes[(nodes + node) * 2 + 1].w;
            if (count > 0) {
                for (uint at = first; at < first + count; ++at) {
                    const float distance = triangle_at(tris + at, within, along);
                    if (distance < 0 || distance > met.distance) continue;
                    const uint number = ray_tris[(tris + at) * 3].w;
                    if (!found || distance < best || (distance == best && number < best_number)) found = true, best = distance, best_triangle = tris + at, best_number = number;
                }
                continue;
            }
            const float left = box_near(within, inside, node_low(nodes + first), node_high(nodes + first));
            const float right = box_near(within, inside, node_low(nodes + first + 1), node_high(nodes + first + 1));
            const bool take_left = left >= 0 && left <= met.distance, take_right = right >= 0 && right <= met.distance;
            if (held + 2 > ray_stack) continue;
            if (take_left && take_right) {
                const bool left_nearer = left <= right;
                stack[held] = left_nearer ? first + 1 : first, far_of[held++] = left_nearer ? right : left;
                stack[held] = left_nearer ? first : first + 1, far_of[held++] = left_nearer ? left : right;
            } else if (take_left) {
                stack[held] = first, far_of[held++] = left;
            } else if (take_right) {
                stack[held] = first + 1, far_of[held++] = right;
            }
        }
        if (found && best < met.distance) met.thing = thing, met.triangle = best_triangle, met.distance = best;
    }
    return met;
}

// The light of what a ray meets (mrender.mesh's `seen_along`): what it gives off, and what the lights send it,
// taken as matt and of its own colour. w: 0 where nothing is met.
float4 seen_along<A : IAbout>(float3 from, float3 way) {
    const RayMet met = ray_nearest(from, way);
    if (met.thing < 0) return float4(0, 0, 0, 0);
    const float3 within = into_mesh(met.thing, float4(from, 1)), along = into_mesh(met.thing, float4(way, 0));
    const float3 first = corner_of(met.triangle, 0), one = corner_of(met.triangle, 1), other = corner_of(met.triangle, 2);
    const float3 face = cross(one, other), there = within + along * met.distance;
    const float whole = dot(face, face);
    if (!(whole > 0)) return float4(0, 0, 0, 0);
    const float by_second = dot(cross(there - first, other), face) / whole, by_third = dot(cross(one, there - first), face) / whole, by_first = 1 - by_second - by_third;
    const uint attrs = met.triangle * 9;
    const float3 n0 = ray_attrs[attrs].xyz, n1 = ray_attrs[attrs + 3].xyz, n2 = ray_attrs[attrs + 6].xyz;
    const float3 own = n0 * by_first + n1 * by_second + n2 * by_third;
    // The mesh's normals to the world: the world-to-mesh's transpose.
    float3 normal = normalize(thing_row(met.thing, 0).xyz * own.x + thing_row(met.thing, 1).xyz * own.y + thing_row(met.thing, 2).xyz * own.z);
    const bool turned = dot(normal, way) > 0;
    if (turned) normal = -normal;
    const float3 colour = thing_row(met.thing, 8).rgb * (ray_attrs[attrs + 2].rgb * by_first + ray_attrs[attrs + 5].rgb * by_second + ray_attrs[attrs + 8].rgb * by_third);
    const float3 gives = thing_row(met.thing, 9).rgb;
    if (thing_row(met.thing, 9).w > 0.5) return float4(colour + gives, 1);
    // Off the face onto the smooth surface it is drawn for (Hanika, 2021), in the mesh's space, taken to the world.
    float3 lift = float3(0, 0, 0);
    {
        const float3 n[3] = { normalize(n0), normalize(n1), normalize(n2) };
        const float3 p[3] = { first, first + one, first + other };
        const float side = float(sign(dot(n[0], face)) + sign(dot(n[1], face)) + sign(dot(n[2], face)));
        if (abs(side) > 2.5 && (any(n0 != n1) || any(n1 != n2))) {
            const float part[3] = { by_first, by_second, by_third };
            const float facing = turned ? -1.0 : 1.0;
            for (int corner = 0; corner < 3; ++corner) {
                const float3 toward = n[corner] * facing;
                lift -= toward * (min(dot(there - p[corner], toward), 0.0) * part[corner]);
            }
            lift = float3(dot(thing_row(met.thing, 3).xyz, lift), dot(thing_row(met.thing, 4).xyz, lift), dot(thing_row(met.thing, 5).xyz, lift));
        }
    }
    const float3 place = from + way * met.distance;
    const float3 lifted = leaving(place + lift, normal);
    float3 light = A::falling(normal);
    const bool shadowed = surface.rays_jitter.z > 0.5;
    const int count = int(surface.eye.w);
    for (int index = 0; index < count; ++index) {
        const Lamp lamp = surface.lamps[index];
        if (lamp.colour_kind.w < 0.5) {
            const float facing = -dot(normal, lamp.toward_cone.xyz);
            if (facing > 0 && !(shadowed && ray_hidden(lifted, -lamp.toward_cone.xyz, 3.4e38))) light += lamp.colour_kind.rgb * facing;
            continue;
        }
        const float3 to = lamp.at_range.xyz - place;
        const float apart = length(to);
        if (!(apart < lamp.at_range.w) || !(apart > 0)) continue;
        const float3 toward = to / apart;
        const float facing = dot(normal, toward);
        if (!(facing > 0)) continue;
        if (lamp.colour_kind.w > 1.5 && -dot(toward, lamp.toward_cone.xyz) < lamp.toward_cone.w) continue;
        const float seen = shadowed ? seen_of(index, lamp.at_range.xyz, lifted, place, normal, toward, apart, false) : 1.0;
        if (!(seen > 0)) continue;
        const float near = 1.0 - (apart / lamp.at_range.w) * (apart / lamp.at_range.w);
        light += lamp.colour_kind.rgb * (lamp.shape.x > 0.5 ? facing * physical_share(lamp, apart, toward) : facing * near * near) * seen;
    }
    return float4(colour * light + gives, 1);
}

// What a smooth surface shows of the things about it (mrender.mesh's `shown_of_others`): the small faces a ray may
// leave by drawn among those the eye sees (Heitz, 2018).
float3 shown_of_others<A : IAbout>(float3 normal, float3 place, float3 toward_eye) {
    const int rays = int(surface.rays.y);
    if (rays <= 0 || surface.rays.x < 0.5 || rough_said > surface.rays.z) return float3(0, 0, 0);
    const float seen = dot(normal, toward_eye);
    if (!(seen > 0)) return float3(0, 0, 0);
    const uint at_pixel = ray_pixel.y * uint(surface.rays.w) + ray_pixel.x;
    uint2 state = mix64(add64(surface.rays_seed.xy, uint2(at_pixel, 0u)));
    const float3 aside = normalize(cross(abs(normal.y) < 0.9 ? float3(0, 1, 0) : float3(1, 0, 0), normal)), other = cross(normal, aside), lifted = leaving(place, normal);
    const float rough = clamp(rough_said, 0.0, 1.0), spread = max(rough * rough, 1e-4);
    const float3 eye_here = float3(dot(toward_eye, aside), dot(toward_eye, other), seen);
    const float3 drawn = normalize(float3(eye_here.x * spread, eye_here.y * spread, eye_here.z));
    const float level = drawn.x * drawn.x + drawn.y * drawn.y;
    const float3 one = level > 1e-12 ? float3(-drawn.y, drawn.x, 0) / sqrt(level) : float3(1, 0, 0), two = cross(drawn, one);
    float3 sum = float3(0, 0, 0);
    [loop] for (int ray = 0; ray < rays; ++ray) {
        const float far = sqrt(next_unit(state));
        const float turn = next_unit(state) * 6.283185307179586;
        const float across = far * cos(turn), shift = 0.5 * (1 + drawn.z);
        const float up = (1 - shift) * sqrt(max(0.0, 1 - across * across)) + shift * far * sin(turn);
        const float3 on = one * across + two * up + drawn * sqrt(max(0.0, 1 - across * across - up * up));
        const float3 small = normalize(float3(on.x * spread, on.y * spread, max(on.z, 1e-6)));
        const float faced = dot(eye_here, small);
        const float3 leaves = small * (2 * faced) - eye_here;
        if (!(leaves.z > 0)) continue;
        const float4 light = seen_along<A>(lifted, aside * leaves.x + other * leaves.y + normal * leaves.z);
        if (!(light.w > 0)) continue;
        const float glance = 1 - max(faced, 0.0), slant = (1 - leaves.z * leaves.z) / (leaves.z * leaves.z);
        sum += light.rgb * mirrors_at(glance * glance * glance * glance * glance, seen) * kept(seen) * (2 / (1 + sqrt(1 + spread * spread * slant)));
    }
    return sum / float(rays);
}
