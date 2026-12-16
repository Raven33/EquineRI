// Reads per_primitive_ms.hlsl's per-primitive and per-vertex values (P101 (5)),
// declared in another order than the mesh shader's: primitive values first,
// with no markup, as on D3D12. Writes red and green from the primitive's
// color, blue from the vertex, alpha 1 when the primitive's tag arrived.

struct Primitive {
    uint tag : TEXCOORD2;
    float3 color : TEXCOORD0;
};

struct Vertex {
    float3 blue : TEXCOORD1;
    float4 position : SV_Position;
};

float4 main(in Primitive primitive, in Vertex vertex) : SV_Target0 {
    return float4(primitive.color.rg, vertex.blue.b, primitive.tag == 7 ? 1.0 : 0.0);
}
