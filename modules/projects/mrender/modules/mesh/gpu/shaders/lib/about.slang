// The surroundings as a picture of light (mrender.mesh's `Surroundings`), every square of it on one sheet with a
// texel about each square that is the texel across its edge (a read between four texels at an edge is then the
// reference's).
struct About {
    float4 shape;        // xy: one over the sheet's width and height; z: the last roughness's number
    float4 squares[18];  // xy: where a square's first texel is; z: how far across it is — 0 … 15 the roughnesses, 16 what falls on a matt surface, 17 the shares
};
// A way's place in a square: an octahedron's eight faces unfolded.
float2 square_of(float3 way) {
    const float3 size = abs(way);
    float2 at = way.xz / (size.x + size.y + size.z);
    if (way.y < 0) at = (float2(1, 1) - abs(at.yx)) * float2(at.x < 0 ? -1.0 : 1.0, at.y < 0 ? -1.0 : 1.0);
    return at * 0.5 + 0.5;
}
