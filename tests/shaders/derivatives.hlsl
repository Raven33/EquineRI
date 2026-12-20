// Derivatives in a compute shader (P123): each thread of an 8x8 group holds
// 3x + 5y, so ddx_fine and ddy_fine are 3 and 5 everywhere. Written as two
// floats per thread, row by row; see compute.derivatives.
#include <equine/root.hlsli>

struct DerivativesRoot {
    uint bufferSlot;
};
EQ_ROOT_DATA(DerivativesRoot, root);

[numthreads(8, 8, 1)]
void main(uint3 thread : SV_GroupThreadID) {
    const float value = 3.0f * thread.x + 5.0f * thread.y;
    RWByteAddressBuffer output = ResourceDescriptorHeap[root.bufferSlot];
    output.Store2((thread.y * 8 + thread.x) * 8, asuint(float2(ddx_fine(value), ddy_fine(value))));
}
