// A mesh shader with per-primitive outputs (P101 (5)): two quads, the left
// half of the screen and the right, whose triangles carry a per-primitive
// color and tag; every vertex carries the same blue. Semantics interleave
// across the two structs (TEXCOORD0 and TEXCOORD2 per primitive, TEXCOORD1
// per vertex), as the DX12 sandbox's renderer does, and per_primitive_ps.hlsl
// declares them in another order.

struct Vertex {
    float4 position : SV_Position;
    float3 blue : TEXCOORD1;
};

struct Primitive {
    float3 color : TEXCOORD0;
    uint tag : TEXCOORD2;
};

[outputtopology("triangle")]
[numthreads(1, 1, 1)]
void main(out vertices Vertex verts[8], out indices uint3 tris[4], out primitives Primitive prims[4]) {
    SetMeshOutputCounts(8, 4);
    const float2 corners[4] = {float2(0, -1), float2(1, -1), float2(1, 1), float2(0, 1)};
    for (uint quad = 0; quad < 2; ++quad) {
        for (uint corner = 0; corner < 4; ++corner) {
            const float2 xy = corners[corner] - float2(quad == 0 ? 1 : 0, 0);
            verts[quad * 4 + corner].position = float4(xy, 0.5, 1);
            verts[quad * 4 + corner].blue = float3(0, 0, 1);
        }
        const uint first = quad * 4;
        tris[quad * 2] = uint3(first, first + 1, first + 2);
        tris[quad * 2 + 1] = uint3(first, first + 2, first + 3);
        for (uint half = 0; half < 2; ++half) {
            prims[quad * 2 + half].color = quad == 0 ? float3(1, 0, 0) : float3(0, 1, 0);
            prims[quad * 2 + half].tag = 7;
        }
    }
}
