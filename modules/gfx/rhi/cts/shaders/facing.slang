// Which side of its triangle a pixel shows (fill's vertex stage and layout): green where it is the front, red the back.
struct VOut {
    float4 pos : SV_Position;
    float4 color : TEXCOORD0;
};

[shader("fragment")]
float4 facing_fs(VOut i, bool front : SV_IsFrontFace) : SV_Target {
    return float4(front ? 0.0 : i.color.r, front ? i.color.g : 0.0, 0, 1);
}
