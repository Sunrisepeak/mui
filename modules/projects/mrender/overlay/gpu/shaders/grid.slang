// The ground's grid over a picture (mrender.overlay's `paint_grid`, the reference): for each pixel, where its ray
// meets the plane, how far that is from the nearest line of each direction in pixels (the ground's change from
// this pixel to the next), the cover that makes, the fade with the distance from the eye, and the depth hiding it —
// read from the picture of how deep what stops the eye is (`mrender.mesh.gpu`'s `record_depth`), the rule
// of `Depth::hides`. Laid over the picture as the reference lays it: colour × alpha + what was there × (1 − alpha),
// worked out here in the picture's own levels and rounded here, then written as that whole level — not left to the
// device's blend, which rounds as each device does (a level off in one pixel of five). Where no line is, the pixel is
// not written.
struct VIn {
    float3 position : TEXCOORD0;  // already in clip space
};
struct VOut {
    float4 clip : SV_Position;
};

[shader("vertex")]
VOut grid_vs(VIn corner) {
    VOut made;
    made.clip = float4(corner.position.xy, 0.5, 1);
    return made;
}

struct Grid {
    float4 unproject[4]; // the inverse of the projection, a row each
    float4 camera[3];    // the turn from the eye's space to the world's (the inverse view's upper three rows)
    float4 both[4];      // projection × view
    float4 eye;         // xyz
    float4 origin;      // xyz; w: the spacing
    float4 first;       // xyz: the first in-plane axis; w: half_cells
    float4 second;      // xyz: the second; w: major_every
    float4 up;          // xyz: the plane's normal; w: the reach (the distance from the eye at which the lines are gone)
    float4 size;        // xy: the picture's width and height; z: the line's width in pixels; w: the depth's tolerance
    float4 flags;       // x: over 0.5 — a reversed depth (1 is nearest)
    float4 lines;       // xy: the number of the line at the origin along the first axis and the second (from the last strong one); zw: where the axes' own lines are from it
    float4 colour[5];   // minor, major, the line along the first axis, the line along the second, every major-th of the major ones
};
[[vk::binding(0, 3)]] ConstantBuffer<Grid> grid : register(b0, space3);
[[vk::binding(0, 2)]] Sampler2D deep : register(t0, space2) : register(s0, space2);
[[vk::binding(1, 2)]] Sampler2D behind : register(t1, space2) : register(s1, space2);  // the picture as it was: a copy of what the grid is laid over

struct Ground {
    bool   ok;
    float2 cell;  // the place in cells along the two axes
    float3 point;
};

// The way the pixel's ray goes, in the world: the point of the pixel's line in the eye's space (the eye is the
// origin there, so the point is the way), turned to look down −z, then to the world's axes. One unprojection, no
// difference of two near points.
float3 way_of(float x, float y) {
    const float4 at = float4(x, y, 0.5, 1);
    const float4 seen = float4(dot(grid.unproject[0], at), dot(grid.unproject[1], at), dot(grid.unproject[2], at), dot(grid.unproject[3], at));
    float3 inside = seen.xyz / seen.w;
    if (inside.z > 0) inside = -inside;
    const float3 normal = normalize(inside);
    return float3(dot(grid.camera[0].xyz, normal), dot(grid.camera[1].xyz, normal), dot(grid.camera[2].xyz, normal));
}

Ground ground_at(float2 pixel) {
    Ground none;
    none.ok = false;
    none.cell = float2(0, 0);
    none.point = float3(0, 0, 0);
    const float x = pixel.x / grid.size.x * 2.0 - 1.0, y = 1.0 - pixel.y / grid.size.y * 2.0;
    const float3 along = way_of(x, y);
    const float across = dot(along, grid.up.xyz);
    if (!(abs(across) > 1e-6)) return none;
    const float reach = dot(grid.origin.xyz - grid.eye.xyz, grid.up.xyz) / across;
    if (!(reach > 0)) return none;
    Ground made;
    made.ok = true;
    made.point = grid.eye.xyz + along * reach;
    const float3 relative = made.point - grid.origin.xyz;
    made.cell = float2(dot(relative, grid.first.xyz), dot(relative, grid.second.xyz)) / grid.origin.w;
    return made;
}

// One direction's cover and colour at a pixel: `place` the coordinate across the lines, `step` its change over a pixel,
// `other` the coordinate along them.
float4 layer(float place, float step, float other, bool second_direction) {
    const float half_cells = grid.first.w;
    const float index = round(place);
    if (abs(index) > half_cells || abs(other) > half_cells) return float4(0, 0, 0, 0);
    const float pixels = abs(place - index) / max(step, 1e-9);
    const float cover = clamp(grid.size.z * 0.5 + 0.5 - pixels, 0.0, 1.0);
    float4 colour = grid.colour[0];
    // Every `major_every`-th: by a float's arithmetic, not an integer remainder (a remainder of a negative line came out 0 on
    // NVIDIA's compiler where it is −1 — −6 % 5 — and the major colour was laid on every line of a negative index).
    const float every = grid.second.w, number = index + (second_direction ? grid.lines.x : grid.lines.y), axis = second_direction ? grid.lines.z : grid.lines.w;
    if (index == axis) colour = second_direction ? grid.colour[3] : grid.colour[2];
    else if (every > 0.5 && abs(number - every * round(number / every)) < 0.25) colour = abs(number - every * every * round(number / (every * every))) < 0.25 ? grid.colour[4] : grid.colour[1];
    return float4(colour.rgb, colour.a * cover);
}

float depth_at(int2 pixel) {
    const int2 held = clamp(pixel, int2(0, 0), int2(int(grid.size.x) - 1, int(grid.size.y) - 1));
    return deep.SampleLevel((float2(held) + 0.5) / grid.size.xy, 0).r;
}

// `Depth::hides`: the point is behind what is drawn at the pixel, past how much the depth changes in a pixel there.
bool hides(int2 pixel, float z) {
    const float here = depth_at(pixel);
    const bool reversed = grid.flags.x > 0.5;
    if (!reversed ? (here >= 1.0 && z <= 1.0) : (here <= 0.0 && z >= 0.0)) return false;
    const float slope = max(max(abs(depth_at(pixel + int2(1, 0)) - here), abs(depth_at(pixel + int2(-1, 0)) - here)),
                            max(abs(depth_at(pixel + int2(0, 1)) - here), abs(depth_at(pixel + int2(0, -1)) - here)));
    if (!reversed) return z > here + slope + grid.size.w * (1.0 - here) + 1e-6;
    return z < here - slope - grid.size.w * here;
}

[shader("fragment")]
float4 grid_fs(VOut frag) : SV_Target {
    const int2 whole = int2(floor(frag.clip.xy));
    const float2 centre = float2(whole) + 0.5;
    const float half_cells = grid.first.w;
    const Ground here = ground_at(centre);
    if (!here.ok || abs(here.cell.x) > half_cells + 1 || abs(here.cell.y) > half_cells + 1) discard;
    const float fade = clamp(1.0 - length(here.point - grid.eye.xyz) / grid.up.w, 0.0, 1.0);
    if (fade <= 0.01) discard;
    const Ground right = ground_at(centre + float2(1, 0)), below = ground_at(centre + float2(0, 1));
    if (!right.ok || !below.ok) discard;
    const float2 step = abs(right.cell - here.cell) + abs(below.cell - here.cell);
    const float4 along_first = layer(here.cell.y, step.y, here.cell.x, false);
    const float4 along_second = layer(here.cell.x, step.x, here.cell.y, true);
    if (along_first.a <= 0 && along_second.a <= 0) discard;
    const float4 at = float4(here.point, 1);
    const float clip_w = dot(grid.both[3], at);
    if (clip_w > 0 && hides(whole, dot(grid.both[2], at) / clip_w)) discard;
    const float alpha_first = along_first.a * fade, alpha_second = along_second.a * fade;
    const float3 colour = along_second.rgb * alpha_second + along_first.rgb * alpha_first * (1.0 - alpha_second);
    const float alpha = alpha_second + alpha_first * (1.0 - alpha_second);
    const float4 was = behind.SampleLevel((float2(whole) + 0.5) / grid.size.xy, 0);
    const float3 level = floor(colour * 255.0 + round(was.rgb * 255.0) * (1.0 - alpha) + 0.5);
    return float4(clamp(level, 0.0, 255.0) / 255.0, was.a);
}
