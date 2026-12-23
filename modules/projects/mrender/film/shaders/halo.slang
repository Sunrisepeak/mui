// A lamp's light in the air about it, added to a frame's light (mrender.film's `Halo`; reference.cpp is the reference).
// Pixels count from the picture's top left, y down.
struct VOut {
    float4 clip : SV_Position;
};

struct Halo {
    float4 place;   // xy: its middle, pixels; z: how far it reaches; w: —
    float4 colour;  // its light at the middle; w: —
    float4 size;    // xy: the picture's width and height; zw: —
};
[[vk::binding(0, 1)]] ConstantBuffer<Halo> lies : register(b0, space1);

// The square it reaches: two triangles.
[shader("vertex")]
VOut halo_vs(uint corner : SV_VertexID) {
    const float2 side = float2(corner == 1 || corner == 2 || corner == 4 ? 1.0 : -1.0, corner == 2 || corner == 4 || corner == 5 ? 1.0 : -1.0);
    const float2 at = lies.place.xy + side * lies.place.z;
    VOut made;
    made.clip = float4(at.x / lies.size.x * 2 - 1, 1 - at.y / lies.size.y * 2, 0.5, 1);
    return made;
}

[[vk::binding(0, 3)]] ConstantBuffer<Halo> halo : register(b0, space3);
[shader("fragment")]
float4 halo_fs(VOut point) : SV_Target {
    const float near = max(0, 1 - length(point.clip.xy - halo.place.xy) / halo.place.z);
    return float4(halo.colour.rgb * (near * near * near * near), 0);
}
