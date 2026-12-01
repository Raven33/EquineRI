---
symbols: [RI::AccelerationStructure, RI::blasSizes, RI::tlasSizes, RI::accelerationStructureRequirements, RI::createAccelerationStructure, RI::destroyAccelerationStructure, RI::cmdBuildBlas, RI::cmdBuildTlas, RI::BlasDesc, RI::BlasTriangles, RI::TlasDesc, RI::AccelerationStructureInstance, RI::AccelerationStructureSizes, RI::AccelerationStructureFlags, RI::AccelerationStructureView]
---

# Inline ray tracing: acceleration structures

## What it does

**Inline ray tracing** lets any shader cast rays with HLSL `RayQuery` against an
**acceleration structure** ([P49](../design-notes/decisions.md#p49)). It is available when
`device.limits.rayTracing` is `true`: on Vulkan, `VK_KHR_acceleration_structure` and
`VK_KHR_ray_query` must be enabled and the driver must accept acceleration structures in the
mutable descriptor heap; on D3D12, the device must support raytracing tier 1.1 or higher.

!!! warning "Known limitation: no Vulkan ray tracing on AMD's Windows driver"
    On Vulkan, shaders read acceleration structures from the same descriptor heap binding as every
    other descriptor because DXC places every `ResourceDescriptorHeap` access there. The driver
    must therefore accept acceleration structures among the heap's mutable descriptor types. RI
    checks support with `vkGetDescriptorSetLayoutSupport` at device creation; if the driver
    refuses, even for a heap of one slot, RI omits acceleration structures from the mutable
    descriptor list and sets `device.limits.rayTracing` to `false`.

    | GPU | Driver | Vulkan ray tracing in RI |
    |---|---|---|
    | AMD RDNA2 integrated GPU ("AMD Radeon(TM) Graphics"), Windows | Adrenalin 26.8.1, Vulkan driver 2.0.353 | **off**: no mutable heap with acceleration structures, at any size |
    | NVIDIA GeForce RTX 3080, Windows | 617.42 | on |
    | AMD Radeon 680M (RDNA2), Linux | Mesa 26.2.2 (RADV) | on |

    Checked 2026-10-11 (logs: `docs/measurements/windows/verify/3f13bfb/heap_probe.txt` in the repository). D3D12 ray
    tracing on the same AMD GPU is unaffected. Newer drivers may lift this restriction: RI queries
    the driver at each device creation, so your code does not need to change.

Building and using an acceleration structure follows five explicit steps:

1. **Describe the geometry**: a **bottom-level acceleration structure (BLAS)** holds triangle
   geometry described by `BlasDesc` (`BlasTriangles`: `float3` positions at a buffer GPU address,
   optionally indexed). A **top-level acceleration structure (TLAS)** holds instances of
   bottom-level structures described by `TlasDesc`, which points to a buffer of
   `AccelerationStructureInstance` records in the 64-byte layout shared by both APIs (a row-major
   3x4 transform, `instanceId`, `mask`, `contributionOffset`, `flags`, and the bottom-level
   structure's `gpuAddress` in `blasAddress`).
2. **Query the sizes**: `RI::blasSizes` and `RI::tlasSizes` return `AccelerationStructureSizes`,
   giving the structure size and the scratch buffer sizes needed for a full build and for an
   update.
3. **Place the structure in your memory**: call `RI::accelerationStructureRequirements(device, size)`
   for the alignment and allowed memory kinds, then call
   `RI::createAccelerationStructure(device, memory, offset, size, topLevel)` (`topLevel` is `false`
   for a BLAS and `true` for a TLAS) ([P31](../design-notes/decisions.md#p31)).
4. **Build in a command list**: record `RI::cmdBuildBlas` or `RI::cmdBuildTlas` with a scratch
   buffer created with `BufferUsage::eReadWrite`. Passing `update = true` refits a structure that
   was built with `AccelerationStructureFlags::eAllowUpdate` in its descriptor after its
   vertices or instances move.
5. **Trace**: bind the top-level structure to a descriptor heap slot with
   [`RI::writeDescriptors`](writeDescriptors.md) using `AccelerationStructureView{.tlas = tlas}`,
   and read it in HLSL with `RaytracingAccelerationStructure tlas = ResourceDescriptorHeap[slot];`.

One-call building with memory and scratch management is left to helpers
([P41](../design-notes/decisions.md#p41)); compaction is not in v1.

## Signature

--8<-- "generated/signatures/RI.createAccelerationStructure.md"

--8<-- "generated/signatures/RI.cmdBuildBlas.md"

--8<-- "generated/signatures/RI.cmdBuildTlas.md"

--8<-- "generated/signatures/RI.BlasTriangles.md"

--8<-- "generated/signatures/RI.AccelerationStructureInstance.md"

## Example

```cpp
RI::cmdBuildBlas(cmd, blas, blasDesc, scratch, 0);
RI::cmdBarrier(cmd, RI::Stage::eAccelerationStructure, RI::Stage::eAccelerationStructure);
RI::cmdBuildTlas(cmd, tlas, tlasDesc, scratch, 0);
RI::cmdBarrier(cmd, RI::Stage::eAccelerationStructure, RI::Stage::eCompute);
RI::cmdDispatch(cmd, groupsX, groupsY, 1); // a shader with RayQuery
```

```hlsl
RaytracingAccelerationStructure tlas = ResourceDescriptorHeap[root.tlasSlot];
RayQuery<RAY_FLAG_FORCE_OPAQUE> query;
query.TraceRayInline(tlas, RAY_FLAG_NONE, 0xff, ray);
query.Proceed();
const bool hit = query.CommittedStatus() == COMMITTED_TRIANGLE_HIT;
```

## How RI does it

- **Vulkan**: `RI::createAccelerationStructure` creates a `VkBuffer` with
  `VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR` placed in your memory and creates a
  `VkAccelerationStructureKHR` on it; builds record `vkCmdBuildAccelerationStructuresKHR`. When
  ray tracing is enabled, the resource heap's mutable descriptor types include
  `VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR`.
- **D3D12**: `RI::createAccelerationStructure` places a buffer resource with
  `D3D12_RESOURCE_FLAG_RAYTRACING_ACCELERATION_STRUCTURE` and
  `D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS`; builds record
  `BuildRaytracingAccelerationStructure`, and `AccelerationStructureView` writes an
  acceleration-structure SRV into the heap slot.

## Rules and errors

- Vertex, index, and instance buffers used as build inputs must be created with
  `BufferUsage::eAccelerationStructureInput`.
- The scratch address (`scratch.gpuAddress + scratchOffset`) must be a multiple of
  `device.limits.accelerationStructureScratchAlignment`, and the scratch range from `scratchOffset`
  must fit `buildScratchSize` (or `updateScratchSize` when `update` is `true`). Place scratch
  buffers on that alignment because `bufferRequirements` for `BufferUsage::eReadWrite` does not
  include it; otherwise validation builds report a **programmer error**.
- Builds must be recorded outside rendering sections (**programmer error** otherwise) and belong
  to `Stage::eAccelerationStructure`. Place a [`cmdBarrier`](cmdBarrier.md) between a bottom-level
  build and any top-level build that reads it, and between the top-level build and the shaders
  that trace it.
- Building into an acceleration structure while shaders trace it is a data race, as with any write.
- Destroy an acceleration structure with `RI::destroyAccelerationStructure` only after the GPU has
  finished all work that uses it, and before freeing its backing `memory`.
- Calling any ray-tracing function when `device.limits.rayTracing` is `false` reports an
  **unsupported** error.

## Related decisions

- [P49](../design-notes/decisions.md#p49): acceleration structures and inline ray tracing.
