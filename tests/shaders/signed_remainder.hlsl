// Signed % in a compute shader (P124): thread (x, y) of a 13x13 group stores
// a % b for a = x - 6 and b = y - 6 (0 when b is 0), row by row. DXC compiles
// it to OpSRem, which Vulkan defines for negative operands only with
// maintenance8; see compute.signed_remainder.
#include <equine/root.hlsli>

struct SignedRemainderRoot {
    uint bufferSlot;
};
EQ_ROOT_DATA(SignedRemainderRoot, root);

[numthreads(13, 13, 1)]
void main(uint3 thread : SV_GroupThreadID) {
    const int a = int(thread.x) - 6;
    const int b = int(thread.y) - 6;
    RWByteAddressBuffer output = ResourceDescriptorHeap[root.bufferSlot];
    output.Store((thread.y * 13 + thread.x) * 4, asuint(b == 0 ? 0 : a % b));
}
