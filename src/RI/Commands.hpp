#pragma once

// Portable recording and submission types (CONTEXT.md P20, P34, P36, P56).

#include <RI/Abi.hpp>
#include <RI/Flags.hpp>
#include <types.hpp>

namespace RI::inline EQUINE_RI_ABI {

// Pipeline stages for coarse barriers (P36): a barrier from `before` to
// `after` makes every write of the `before` stages visible to every access of
// the `after` stages. Graphics stages come with graphics pipelines.
enum class Stage : uint32 {
    eNone = 0,
    eCopy = rvl::eBit(0),
    eCompute = rvl::eBit(1),
    eIndirect = rvl::eBit(2), // reading indirect arguments (P48)
    eVertex = rvl::eBit(3),   // index-buffer reads and every shader before rasterization: vertex, hull, domain, geometry, task, mesh
    ePixel = rvl::eBit(4),    // pixel shading
    eRenderTarget = rvl::eBit(5),  // color attachment reads and writes
    eDepthStencil = rvl::eBit(6),  // depth/stencil tests and writes
    eAccelerationStructure = rvl::eBit(7), // acceleration structure builds (P49)
    eAll = rvl::eBit(31),
};
makeBitmask(Stage)

// Indirect execution (P48): what the GPU-written arguments describe. Each
// argument struct has the same layout on both backends.
enum class IndirectKind : uint8 { eDraw, eDrawIndexed, eDrawMesh, eDispatch };

struct DrawIndirectArgs {
    uint32 vertexCount;
    uint32 instanceCount;
    uint32 firstVertex;
    uint32 firstInstance;
};
struct DrawIndexedIndirectArgs {
    uint32 indexCount;
    uint32 instanceCount;
    uint32 firstIndex;
    int32 vertexOffset;
    uint32 firstInstance;
};
struct DispatchIndirectArgs { // also mesh draws: task (or mesh) groups
    uint32 x;
    uint32 y;
    uint32 z;
};

// Group counts, one rule on both backends (P106: D3D12's limits, which
// Vulkan guarantees as minimums). Checked on cmdDispatch and cmdDrawMesh in
// validation builds; indirect arguments must keep them too, unchecked.
inline constexpr uint32 kMaxGroupsPerDimension = 65535;
inline constexpr uint64 kMaxMeshGroups = uint64{1} << 22; // x * y * z of one mesh draw

// The most root data any backend allows (P107; D3D12: 64 root constants). The
// device's own limit, DeviceLimits::maxRootDataSize, may be lower.
inline constexpr uint32 kMaxRootDataSize = 256;

// Bindful constant buffers (P112): EQ_CONSTANT_BUFFER slots 0 to
// kMaxConstantBuffers - 1. Each slot a pipeline declares takes
// kConstantBufferRootCost bytes of the root budget (D3D12: a root CBV is 2
// root DWORDs), so root data + 8 bytes per slot fit in maxRootDataSize on every
// backend. Offsets are multiples of kConstantBufferAlignment (D3D12's rule).
inline constexpr uint32 kMaxConstantBuffers = 8;
inline constexpr uint32 kConstantBufferRootCost = 8;
inline constexpr uint64 kConstantBufferAlignment = 256;

// The most bytes one cmdWriteSmallData may write (P107): it is for a few
// values, recorded into the command list itself.
inline constexpr uint32 kMaxSmallWriteSize = 64;

// Bytes from one indirect record to the next (P48): the arguments of `kind`,
// preceded at Level 2 by `rootDataSize` bytes of root data (rounded up to 4).
constexpr uint32 indirectStride(IndirectKind kind, uint32 rootDataSize = 0) {
    const uint32 args = kind == IndirectKind::eDraw          ? sizeof(DrawIndirectArgs)
                        : kind == IndirectKind::eDrawIndexed ? sizeof(DrawIndexedIndirectArgs)
                                                             : sizeof(DispatchIndirectArgs);
    return (rootDataSize + 3) / 4 * 4 + args;
}

// A point on a queue's GPU timeline (P20): reached when the GPU has finished
// the submission that returned it. Values only grow; 0 is always reached.
struct TimelinePoint {
    uint64 value = 0;
};

} // namespace RI
