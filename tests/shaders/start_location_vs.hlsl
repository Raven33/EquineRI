// fullscreen_vs's triangle for the draw's vertices 3 to 5 of instance 1, counted
// with SV_StartVertexLocation and SV_StartInstanceLocation added back (P117,
// shader model 6.8). Other vertices and instances are moved off screen.
#include <equine/root.hlsli>

struct DrawRoot {
    float4 color;
    float depth;
};
EQ_ROOT_DATA(DrawRoot, root);

float4 main(uint vertexId : SV_VertexID, uint instanceId : SV_InstanceID, uint startVertex : SV_StartVertexLocation,
            uint startInstance : SV_StartInstanceLocation) : SV_Position {
    const uint vertex = vertexId + startVertex - 3;
    const float2 uv = float2((vertex << 1) & 2, vertex & 2);
    const float shift = vertex < 3 && instanceId + startInstance == 1 ? 0.0 : 8.0;
    return float4(uv * float2(2, -2) + float2(-1 + shift, 1), root.depth, 1);
}
