// Rays on the device (D-428): the trees the reference is given (`mlibs.geom`'s Bvh, `Pass::cast`), walked in the
// fragment — shadows of a light, balls of it among them, and what a smooth surface shows of the rest. The rules are
// the reference's (mrender.mesh): the same rays asked, spread the same way, from the same random sequence.
// Included by mesh.slang where OMUI_RAYS is defined.

#include "hash.slang"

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

// How much of lamp `index` gets past what is between it and a place (mrender.mesh's `seen_of`): all or none of a sun
// (`along`, `apart` very far) or of a point by one ray; of a ball, at places of the disc it shows the place.
// (One call of `ray_hidden`, and one of this: what a driver inlines at each call it compiles again, and the trees'
// walk is large — a call a lamp and a bounce took it eight seconds.)
float seen_of(int index, bool sun, float3 middle, float3 lifted, float3 place, float3 normal, float3 along, float apart, bool closely) {
    const float4 said = surface.lamp_draw[index];
    const float radius = sun ? 0.0 : said.z;
    const int column = int(ray_pixel.x), row = int(ray_pixel.y);
    const float2 draw = float2(frac(unevenly(column, row) + surface.rays_jitter.x + 0.5 + said.x), frac(unevenly(row + 31, column + 17) + surface.rays_jitter.y + 0.5 + said.y));
    // What is asked: `count` questions — `how` 0: one, at the draw; 1: the rim's four, and the sixteen where they
    // disagree; 2: the places of the square from `first` on, turned by `turned`.
    int how = 0, first = 0, count = 1;
    float2 turned = draw;
    float2 rim[4] = { draw, draw, draw, draw };
    if (radius > 0 && closely && radius * surface.ball_rule.x > apart) {
        if (surface.of_instants.x > 1.5) {
            // One of the instants added: its share of the places, turned without the jitter (`Options::instants`).
            how = 2, turned = float2(frac(unevenly(column, row) + 0.5 + said.x), frac(unevenly(row + 31, column + 17) + 0.5 + said.y));
            count = int(surface.of_instants.z), first = int(surface.of_instants.y) * count;
        } else {
            // (The rim's two places are one in `ball_rule.y`: the far one; the near one is as far from the other side.)
            const float side = surface.ball_rule.z * (2 * draw.x - 1), edge = surface.ball_rule.y, other = 1 - edge;
            rim[0] = float2(edge, 0.5 + side / 2), rim[1] = float2(0.5 - side / 2, edge), rim[2] = float2(other, 0.5 - side / 2), rim[3] = float2(0.5 + side / 2, other);
            how = 1, count = 4;
        }
    }
    int seen = 0, nth = 0;
    [loop] while (nth < count) {
        float3 toward = along;
        float reach = apart;
        if (radius > 0) {
            float2 at = how == 0 ? draw : rim[nth & 3];
            if (how == 2) {
                const int which = (first + nth) & 15;
                const float4 pair = surface.ball_places[which / 2];
                at = frac(turned + ((which & 1) == 0 ? pair.xy : pair.zw));
            }
            // Of what is under the surface's own horizon the part across the ball's middle is asked.
            float3 to = on_ball(middle, radius, place, at) - place;
            if (!(dot(to, normal) > 0)) to = on_ball(middle, radius, place, float2(1, 1) - at) - place;
            reach = length(to);
            toward = reach > 0 ? to / reach : along;
            if (!(reach > 0)) reach = -1;
        }
        seen += ray_hidden(lifted, toward, reach) ? 0 : 1;
        if (++nth == 4 && how == 1) {
            if (seen == 0 || seen == 4) break;
            how = 2, nth = 0, seen = 0, count = 16;
        }
    }
    return float(seen) / float(count);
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

// What a ray meets, as its lights are asked about it (mrender.mesh's `seen_along`): nothing (0), a thing no light
// changes (1: `gives` is all of it), or a place on a matt surface of its own colour (2).
struct RaySurface {
    int    kind;
    float3 place, lifted, normal, colour, gives;
};
RaySurface met_along(float3 from, float3 way) {
    RaySurface found;
    found.kind = 0;
    found.place = found.lifted = found.normal = found.colour = found.gives = float3(0, 0, 0);
    const RayMet met = ray_nearest(from, way);
    if (met.thing < 0) return found;
    const float3 within = into_mesh(met.thing, float4(from, 1)), along = into_mesh(met.thing, float4(way, 0));
    const float3 first = corner_of(met.triangle, 0), one = corner_of(met.triangle, 1), other = corner_of(met.triangle, 2);
    const float3 face = cross(one, other), there = within + along * met.distance;
    const float whole = dot(face, face);
    if (!(whole > 0)) return found;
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
    if (thing_row(met.thing, 9).w > 0.5) {
        found.kind = 1, found.gives = colour + gives;
        return found;
    }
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
    found.kind = 2, found.place = from + way * met.distance, found.normal = normal;
    found.lifted = leaving(found.place + lift, normal);
    found.colour = colour, found.gives = gives;
    return found;
}

// How much of each lamp the pixel's own surface gets (`ask_rays`; 1 where no ray shadows).
static float lamp_seen[8];

// Every question the pixel's shading asks by rays, in one walk over the points asked about: the surface itself, then
// what each of its mirror's rays meets — so that a lamp's places are asked at one call (mrender.mesh's `seen_of`
// for each, and `shown_of_others`). The surface's shadows are left in `lamp_seen`; returned: what a smooth surface
// shows of the things about it, the small faces a ray may leave by drawn among those the eye sees (Heitz, 2018).
float3 ask_rays<A : IAbout>(float3 normal, float3 coat_normal, float3 place, float3 toward_eye, bool matt, bool coated_) {
    const bool shadowed = surface.rays_jitter.z > 0.5;
    const int count = int(surface.eye.w);
    [loop] for (int index = 0; index < 8; ++index) lamp_seen[index] = 1.0;
    const float seen = dot(normal, toward_eye);
    int rays = int(surface.rays.y);
    if (matt || surface.rays.x < 0.5 || rough_said > surface.rays.z || !(seen > 0)) rays = 0;
    const uint at_pixel = ray_pixel.y * uint(surface.rays.w) + ray_pixel.x;
    uint2 state = mix64(add64(surface.rays_seed.xy, uint2(at_pixel, 0u)));
    // The instants added take the stream's rays one after another, two numbers a ray.
    if (surface.of_instants.x > 1.5) state = add64(state, mul64(golden64, uint2(2u * uint(surface.of_instants.w) * uint(max(rays, 0)), 0u)));
    const float3 aside = normalize(cross(abs(normal.y) < 0.9 ? float3(0, 1, 0) : float3(1, 0, 0), normal)), other = cross(normal, aside), lifted = leaving(place, normal);
    const float rough = clamp(rough_said, 0.0, 1.0), spread = max(rough * rough, 1e-4);
    const float3 eye_here = float3(dot(toward_eye, aside), dot(toward_eye, other), seen);
    const float3 drawn = normalize(float3(eye_here.x * spread, eye_here.y * spread, eye_here.z));
    const float level = drawn.x * drawn.x + drawn.y * drawn.y;
    const float3 one = level > 1e-12 ? float3(-drawn.y, drawn.x, 0) / sqrt(level) : float3(1, 0, 0), two = cross(drawn, one);
    float3 sum = float3(0, 0, 0);
    [loop] for (int at = shadowed ? 0 : 1; at <= rays; ++at) {
        RaySurface point;
        point.kind = 2, point.place = place, point.lifted = lifted, point.normal = normal, point.colour = point.gives = float3(0, 0, 0);
        // (What the ray's light is taken by, in the order it is multiplied.)
        float3 by_mirrors = float3(0, 0, 0), by_kept = float3(0, 0, 0);
        float by_slant = 0;
        if (at > 0) {
            const float far = sqrt(next_unit(state));
            const float turn = next_unit(state) * 6.283185307179586;
            const float across = far * cos(turn), shift = 0.5 * (1 + drawn.z);
            const float up = (1 - shift) * sqrt(max(0.0, 1 - across * across)) + shift * far * sin(turn);
            const float3 on = one * across + two * up + drawn * sqrt(max(0.0, 1 - across * across - up * up));
            const float3 small = normalize(float3(on.x * spread, on.y * spread, max(on.z, 1e-6)));
            const float faced = dot(eye_here, small);
            const float3 leaves = small * (2 * faced) - eye_here;
            if (!(leaves.z > 0)) continue;
            point = met_along(lifted, aside * leaves.x + other * leaves.y + normal * leaves.z);
            if (point.kind == 0) continue;
            const float glance = 1 - max(faced, 0.0), slant = (1 - leaves.z * leaves.z) / (leaves.z * leaves.z);
            by_mirrors = mirrors_at(glance * glance * glance * glance * glance, seen), by_kept = kept(seen);
            by_slant = 2 / (1 + sqrt(1 + spread * spread * slant));
        }
        float3 light = at > 0 && point.kind == 2 ? A::falling(point.normal) : float3(0, 0, 0);
        [loop] for (int index = 0; index < count && point.kind == 2; ++index) {
            const Lamp lamp = surface.lamps[index];
            const bool sun = lamp.colour_kind.w < 0.5;
            float3 toward = -lamp.toward_cone.xyz;
            float apart = 3.4e38;
            if (!sun) {
                const float3 to = lamp.at_range.xyz - point.place;
                apart = length(to);
                // (The surface's own: a ball that says what it shows is seen in it from any distance.)
                const bool shows = at == 0 && !matt && lamp.ball.w > 0 && any(lamp.ball.rgb > 0);
                if (!(apart > 0) || (!(apart < lamp.at_range.w) && !shows)) continue;
                toward = to / apart;
                if (lamp.colour_kind.w > 1.5 && -dot(toward, lamp.toward_cone.xyz) < lamp.toward_cone.w) continue;
            }
            const float facing = dot(point.normal, toward);
            // (A clear coat over the surface asks by its own normal, the shadows by the surface's.)
            if (!(facing > 0 || (at == 0 && coated_ && dot(coat_normal, toward) > 0))) continue;
            const float got = shadowed ? seen_of(index, sun, lamp.at_range.xyz, point.lifted, point.place, point.normal, toward, apart, at == 0) : 1.0;
            if (at == 0) {
                lamp_seen[index] = got;
                continue;
            }
            if (!(got > 0)) continue;
            if (sun) {
                light += lamp.colour_kind.rgb * facing * got;
                continue;
            }
            const float near = 1.0 - (apart / lamp.at_range.w) * (apart / lamp.at_range.w);
            light += lamp.colour_kind.rgb * (lamp.shape.x > 0.5 ? facing * physical_share(lamp, apart, toward) : facing * near * near) * got;
        }
        if (at > 0) sum += (point.kind == 1 ? point.gives : point.colour * light + point.gives) * by_mirrors * by_kept * by_slant;
    }
    return rays > 0 ? sum / float(rays) : float3(0, 0, 0);
}
