// A mesh's corners moved on the device, one an invocation: mrender.mesh's `morph` (each target's moves at its weight,
// in the targets' order), then its `bend` (the joints' matrices by the corner's shares; a normal by the cofactor),
// written where the pass draws them from, whole: the buffer of the frame before the last holds nothing to keep.
[[vk::binding(0, 0)]] StructuredBuffer<float> rest   : register(t0, space0);  // gpu.cpp's Corner at rest: 18 a corner
[[vk::binding(1, 0)]] StructuredBuffer<float> moves  : register(t1, space0);  // a target after a target, `per_move` a corner: how far its place goes, then its normal, its tangent
[[vk::binding(2, 0)]] StructuredBuffer<uint>  shares : register(t2, space0);  // 6 a corner: its four joints, two to a word, then their weights
[[vk::binding(3, 0)]] StructuredBuffer<uint>  pose   : register(t3, space0);  // the targets with a weight: which, how much; then a matrix a joint: 12, column by column
[[vk::binding(0, 1)]] RWStructuredBuffer<float> corners : register(u0, space1);
struct Params {
    uint count;     // corners
    uint targets;   // with a weight
    uint per_move;  // 3, 6 or 9
    uint normals;   // the targets move them
    uint tangents;
    uint joints;    // matrices given; 0: not bent
    uint pad0, pad1;
};
[[vk::binding(0, 2)]] ConstantBuffer<Params> params : register(b0, space2);

static const uint per_corner = 18;

float3 rest_at(uint at) { return float3(rest[at], rest[at + 1], rest[at + 2]); }
float3 move_at(uint at) { return float3(moves[at], moves[at + 1], moves[at + 2]); }
float3 column(uint joint, uint which) {
    const uint at = params.targets * 2 + joint * 12 + which * 3;
    return float3(asfloat(pose[at]), asfloat(pose[at + 1]), asfloat(pose[at + 2]));
}
// Of length 1 after what was done to it; one that came to nothing is as it was.
float3 lengthened(float3 direction, float3 was) {
    const float size = dot(direction, direction);
    return size > 0 ? direction * (1.0 / sqrt(size)) : was;
}

[shader("compute")]
[numthreads(64, 1, 1)]
void moved(uint3 id : SV_DispatchThreadID) {
    const uint corner = id.x;
    if (corner >= params.count) return;
    const uint at = corner * per_corner;
    float3 place = rest_at(at), normal = rest_at(at + 3), tangent = rest_at(at + 8);
    if (params.targets > 0) {
        const float3 was_normal = normal, was_tangent = tangent;
        for (uint each = 0; each < params.targets; ++each) {
            const uint from = (pose[each * 2] * params.count + corner) * params.per_move;
            const float weight = asfloat(pose[each * 2 + 1]);
            place += move_at(from) * weight;
            if (params.normals != 0) normal += move_at(from + 3) * weight;
            if (params.tangents != 0) tangent += move_at(from + 3 + params.normals * 3) * weight;
        }
        if (params.normals != 0) normal = lengthened(normal, was_normal);
        if (params.tangents != 0) tangent = lengthened(tangent, was_tangent);
    }
    if (params.joints > 0) {
        float3 across = 0, up = 0, out_of = 0, to = 0;
        for (uint which = 0; which < 4; ++which) {
            const uint joint = (shares[corner * 6 + which / 2] >> ((which % 2) * 16)) & 0xffff;
            const float share = asfloat(shares[corner * 6 + 2 + which]);
            if (share == 0 || joint >= params.joints) continue;
            across += column(joint, 0) * share, up += column(joint, 1) * share, out_of += column(joint, 2) * share, to += column(joint, 3) * share;
        }
        place = across * place.x + up * place.y + out_of * place.z + to;
        // The cofactor: det times the inverse transposed, turned the right way where the matrix turns a surface over.
        const float3 first = cross(up, out_of), second = cross(out_of, across), third = cross(across, up);
        const float3 bent = (first * normal.x + second * normal.y + third * normal.z) * (dot(across, first) < 0 ? -1.0 : 1.0);
        normal = lengthened(bent, normal);
        if (any(tangent != 0)) tangent = lengthened(across * tangent.x + up * tangent.y + out_of * tangent.z, tangent);
    }
    // Its texture coordinates and colours, which do not move.
    corners[at + 6] = rest[at + 6], corners[at + 7] = rest[at + 7], corners[at + 11] = rest[at + 11];
    for (uint still = 12; still < per_corner; ++still) corners[at + still] = rest[at + still];
    corners[at] = place.x, corners[at + 1] = place.y, corners[at + 2] = place.z;
    corners[at + 3] = normal.x, corners[at + 4] = normal.y, corners[at + 5] = normal.z;
    corners[at + 8] = tangent.x, corners[at + 9] = tangent.y, corners[at + 10] = tangent.z;
}
