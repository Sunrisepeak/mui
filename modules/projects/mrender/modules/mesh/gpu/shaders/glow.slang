// A picture of light developed (mrender.mesh's `Glow`, the reference): what is brighter than the display shows spread
// to the pixels about it — one box pass along a row or a column, the first of them taking only what is above the
// threshold, the spreads of a lens's three summed — and at the end, at each pixel, the light and what spread, the
// vignette, the grade, the grain, the tone and the display's curve. Texels are read at their middles, one for one.
#include "lib/hash.slang"
#include "lib/encoded.slang"
struct VIn {
    float3 position : TEXCOORD0;  // already in clip space
    float3 normal : TEXCOORD1;    // not used: the pass's one layout of corners
};
struct VOut {
    float4 clip : SV_Position;
};

[shader("vertex")]
VOut glow_vs(VIn corner) {
    VOut made;
    made.clip = float4(corner.position.xy, 0.5, 1);
    return made;
}

struct Glow {
    float4 size;    // xy: the picture's width and height; zw: one over them
    float4 along;   // xy: one texel along the pass (1, 0) or (0, 1); z: the radius; w: over 0.5 — take only what is above the threshold
    float4 amount;  // x: the threshold; y: the strength (into a lens's sum, the spread's share); z: the exposure; w: 1 — the filmic curve; 2 — the neutral one
    float4 lens;    // x: the vignette; y: the grain; z: over 0.5 — dithered; w: over 0.5 — graded
    float4 grade;   // x: the contrast; y: the saturation
    float4 shadows; // the grade's colour for the dark, its own lightness taken out
    float4 lights;  // and for the light
    uint4 frame;    // xy: the grain's frame times the golden step, low word and high
};
[[vk::binding(0, 3)]] ConstantBuffer<Glow> glow : register(b0, space3);
[[vk::binding(0, 2)]] Sampler2D first : register(t0, space2) : register(s0, space2);
[[vk::binding(1, 2)]] Sampler2D second : register(t1, space2) : register(s1, space2);

float3 excess(float3 light) {
    const float brightest = max(light.r, max(light.g, light.b));
    return brightest > glow.amount.x ? light * ((brightest - glow.amount.x) / brightest) : float3(0, 0, 0);
}

[shader("fragment")]
float4 spread_fs(VOut point) : SV_Target {
    const float2 here = floor(point.clip.xy);
    const int radius = int(glow.along.z);
    float3 sum = float3(0, 0, 0);
    for (int offset = -radius; offset <= radius; ++offset) {
        const float2 there = here + glow.along.xy * float(offset);
        // Past the picture's edge there is nothing.
        if (there.x < 0 || there.y < 0 || there.x >= glow.size.x || there.y >= glow.size.y) continue;
        const float3 value = first.SampleLevel((there + 0.5) * glow.size.zw, 0).rgb;
        sum += glow.along.w > 0.5 ? excess(value) : value;
    }
    return float4(sum / float(radius * 2 + 1), 1);
}

// One spread into the lens's sum, by its share (the target adds).
[shader("fragment")]
float4 gathered_fs(VOut point) : SV_Target { return float4(first.SampleLevel((floor(point.clip.xy) + 0.5) * glow.size.zw, 0).rgb * glow.amount.y, 1); }

float lightness(float3 of) { return dot(of, float3(0.2126, 0.7152, 0.0722)); }
// The grain's number at a place, about 0 (mrender.mesh's).
float grain_at(uint x, uint y) {
    const uint bits = finalize64(add64(uint2(y, x), glow.frame.xy)).x;
    return float(bits & 0xffffu) / 65535.0 + float((bits >> 16) & 0xffffu) / 65535.0 - 1.0;
}

// `first`: the light; `second`: what spread.
[shader("fragment")]
float4 shown_fs(VOut point) : SV_Target {
    const float2 at = (floor(point.clip.xy) + 0.5) * glow.size.zw;
    float3 colour = first.SampleLevel(at, 0).rgb + second.SampleLevel(at, 0).rgb * glow.amount.y;
    const uint2 here = uint2(point.clip.xy);
    if (glow.lens.x > 0) {
        const float2 place = at * 2 - 1;
        const float far = dot(place, place) / 2;
        colour *= 1 - glow.lens.x * far * far * (3 - 2 * far);
    }
    // mrender.mesh's `Grade`: about a middle grey of 0.18.
    if (glow.lens.w > 0.5) {
        if (glow.grade.x != 1) {
            for (int part = 0; part < 3; ++part) colour[part] = colour[part] > 0 ? 0.18 * pow(colour[part] / 0.18, glow.grade.x) : 0.0;
        }
        const float level = lightness(colour);
        colour = float3(level, level, level) + (colour - float3(level, level, level)) * glow.grade.y;
        const float lit = level / (level + 0.18);
        colour = max(colour * (glow.shadows.rgb * (1 - lit) + glow.lights.rgb * lit), float3(0, 0, 0));
    }
    // mrender.mesh's grain: four of its numbers, most in the middle greys.
    if (glow.lens.y > 0) {
        const float level = lightness(colour);
        const float seen = 4 * 0.18 * level / ((level + 0.18) * (level + 0.18));
        colour *= max(0.0, 1 + glow.lens.y * seen * (grain_at(here.x, here.y) + grain_at(here.x + 1, here.y) + grain_at(here.x, here.y + 1) + grain_at(here.x + 1, here.y + 1)));
    }
    colour *= glow.amount.z;
    // mrender.mesh's `Tone`. Neutral: as it is but for a lift off black, and above 0.76 the brightest part drawn toward 1.
    if (glow.amount.w > 1.5) {
        colour = max(colour, float3(0, 0, 0));
        const float least = min(colour.r, min(colour.g, colour.b));
        colour -= least < 0.08 ? least - 6.25 * least * least : 0.04;
        const float peak = max(colour.r, max(colour.g, colour.b));
        if (peak >= 0.76) {
            const float drawn = 1.0 - 0.24 * 0.24 / (peak + 0.24 - 0.76);
            colour *= drawn / peak;
            colour = lerp(colour, float3(drawn, drawn, drawn), 1.0 - 1.0 / (0.15 * (peak - drawn) + 1.0));
        }
    }
    // Filmic: bent toward white as it grows.
    else if (glow.amount.w > 0.5) colour = max(colour, float3(0, 0, 0)) * (2.51 * max(colour, float3(0, 0, 0)) + 0.03) / (max(colour, float3(0, 0, 0)) * (2.43 * max(colour, float3(0, 0, 0)) + 0.59) + 0.14);
    float3 shown = float3(encoded(colour.r), encoded(colour.g), encoded(colour.b));
    // Dithered as the reference: a pixel's own step added to its level of 256, and the level below taken.
    if (glow.lens.z > 0.5) shown = floor(min(shown * 255.0 + unevenly(int(here.x), int(here.y)), 255.0)) / 255.0;
    return float4(shown, 1);
}
