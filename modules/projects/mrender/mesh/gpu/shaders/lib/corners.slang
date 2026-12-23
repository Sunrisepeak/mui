// The corners the passes over a mesh draw by: what a corner says (mrender.mesh's vertices), the draw's matrices,
// and a corner carried by them. OMUI_MOVED: a corner also says where it was a frame ago, and a draw how the last
// frame saw it. A pass that reads not every input declares them all the same, so that those after keep their
// places (Slang numbers them in order).
struct VIn {
    float3 position : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float2 uv : TEXCOORD2;
    float4 tangent : TEXCOORD3;  // the way a picture's first coordinate grows over the surface; w: the side its second is on (all 0: none)
    float2 second : TEXCOORD4;   // the mesh's second set of texture coordinates (0 where it has none)
    float4 colour : TEXCOORD5;   // the mesh's own at the corner, linear; its fourth what it hides (white where it has none)
#ifdef OMUI_MOVED
    float3 was : TEXCOORD6;      // where the corner was a frame ago in the mesh (a bent mesh's last; else `position`)
#endif
};
struct Draw {
    float4 to_clip[4];   // rows: the corner, in the mesh's own space, to clip space
    float4 to_world[3];  // rows
    float4 normals[3];   // rows: the inverse transposed
#ifdef OMUI_MOVED
    float4 before[4];    // rows: the corner to the last frame's clip space (no jitter)
#endif
};
[[vk::binding(0, 1)]] ConstantBuffer<Draw> draw : register(b0, space1);

float4 clip_of(float3 position) {
    const float4 at = float4(position, 1);
    return float4(dot(draw.to_clip[0], at), dot(draw.to_clip[1], at), dot(draw.to_clip[2], at), dot(draw.to_clip[3], at));
}
float3 place_of(float3 position) {
    const float4 at = float4(position, 1);
    return float3(dot(draw.to_world[0], at), dot(draw.to_world[1], at), dot(draw.to_world[2], at));
}
float3 normal_of(float3 normal) {
    return float3(dot(draw.normals[0].xyz, normal), dot(draw.normals[1].xyz, normal), dot(draw.normals[2].xyz, normal));
}
