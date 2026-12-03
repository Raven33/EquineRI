// fullscreen_vs's triangle for instance 0; later instances are moved off screen.
#include <equine/root.hlsli>

struct DrawRoot {
    float4 color;
    float depth;
};
EQ_ROOT_DATA(DrawRoot, root);

float4 main(uint vertex : SV_VertexID, uint instance : SV_InstanceID) : SV_Position {
    const float2 uv = float2((vertex << 1) & 2, vertex & 2);
    const float shift = instance == 0 ? 0.0 : 8.0;
    return float4(uv * float2(2, -2) + float2(-1 + shift, 1), root.depth, 1);
}
