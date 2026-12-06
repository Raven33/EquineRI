// Instanced (three runs per point): run i writes a full-screen triangle into
// layer i of the depth attachment at depth (i + 1) / 4, as a one-pass shadow
// map for three lights would.
struct VertexOut {
    float4 position : SV_Position;
    float4 color : COLOR0;
};

struct LayerOut {
    float4 position : SV_Position;
    uint layer : SV_RenderTargetArrayIndex;
};

[instance(3)]
[maxvertexcount(3)]
void main(point VertexOut input[1], uint instance : SV_GSInstanceID, inout TriangleStream<LayerOut> stream) {
    for (uint vertex = 0; vertex < 3; ++vertex) {
        const float2 uv = float2((vertex << 1) & 2, vertex & 2);
        LayerOut o;
        o.position = float4(uv * float2(2, -2) + float2(-1, 1), (instance + 1) / 4.0, 1);
        o.layer = instance;
        stream.Append(o);
    }
}
