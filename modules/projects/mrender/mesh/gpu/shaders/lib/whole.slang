// Whether a surface is there at a pixel, for the passes that draw no colour: what they ask of the draw's
// material (mrender.mesh's `Material::cutout`, `opacity`, `two_sided`), the colour pass's own questions asked the
// same way — its opacity, by its picture's cover over the strip the pixel covers of it, against the cut, and
// whether it is seen from behind.
#include "picture.slang"

struct Whole {
    float4 picture;  // the draw's base picture: xy its width and height; z how many sizes it has (0: none)
    float4 cut;      // x: where the surface hides less than this it is not there (0: whole); y: how much it hides;
                     // z: over 0.5 — it is seen from both sides; w: over 0.5 — its place mirrors it
    float4 placing[2];  // how the picture is laid over the surface (mrender.mesh's `Placing`): its place across, and down, each of (u, v, 1)
                        // of a set; the first's w: 1 the mesh's second set
};
[[vk::binding(0, 2)]] Sampler2D picture_map : register(t0, space2) : register(s0, space2);

// The mesh's texture coordinates (`both`: its first set and its second) as the material lays its pictures.
float2 placed(Whole whole, float4 both) {
    const float2 uv = whole.placing[0].w > 0.5 ? both.zw : both.xy;
    return float2(dot(whole.placing[0].xyz, float3(uv, 1)), dot(whole.placing[1].xyz, float3(uv, 1)));
}
// Whether the surface is turned away from the eye: by the way round of its triangle's corners, as the reference tells it;
// the other way where its place mirrors it.
bool turned_away(Whole whole, bool front) { return front == (whole.cut.w > 0.5); }
// Whether the surface is cut out where the mesh's own colour hides `hides_at` of it and its picture covers `cover`
// (1: it has none).
bool cut_away(Whole whole, float hides_at, float cover) { return whole.cut.y * hides_at * cover < whole.cut.x; }
// True where nothing of the surface is drawn at this pixel: turned away (and of one side), beyond the view's far
// cut (`eye_w` 1 or −1: a depth past the half that way; 2 or −2: there is no cut to make), or cut out. `depth`:
// the pixel's own; `hides_at`: what the mesh's colour hides there; `uv`: the mesh's two sets; `right` and
// `down`: how far its place in its picture moves to the next pixel across and below.
bool left_out(Whole whole, float eye_w, float depth, float hides_at, float4 uv, bool front, float2 right, float2 down) {
    if (whole.cut.z < 0.5 && turned_away(whole, front)) return true;
    if (abs(eye_w) < 1.5 && (depth - 0.5) * eye_w > 0) return true;
    if (whole.cut.x > 0) {
        const float cover = whole.picture.z > 0.5 ? picture_over(picture_map, whole.picture, placed(whole, uv), right, down).a : 1.0;
        if (cut_away(whole, hides_at, cover)) return true;
    }
    return false;
}
