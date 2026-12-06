---
symbols: [RI::cmdDraw, RI::cmdSetIndexBuffer, RI::cmdDrawIndexed, RI::IndexFormat, RI::cmdDrawMesh, RI::kMaxMeshGroups]
---

# RI::cmdDraw, RI::cmdDrawIndexed, RI::cmdDrawMesh

## What it does

`RI::cmdDraw(cmd, vertexCount, instanceCount, firstVertex, firstInstance)` draws
`vertexCount` vertices, repeated `instanceCount` times (1 by default), starting at
`firstVertex` and `firstInstance` (both 0 by default). It uses the graphics pipeline set by
[`cmdSetPipeline`](cmdSetPipeline.md) and the root data set by
[`cmdSetRootData`](cmdSetRootData.md), and renders into the open
[rendering section](../concepts/rendering.md).

RI has no vertex buffers ([P39](../design-notes/decisions.md#p39)). Instead, the vertex shader
receives `SV_VertexID` (from 0 to `vertexCount - 1`) and
`SV_InstanceID`, and reads vertex data directly from buffers in the descriptor heap—a pattern
called **vertex pulling**. A full-screen triangle needs no buffer data at all:

```hlsl
--8<-- "snippets/hlsl/doc_triangle_vs.hlsl:main"
```

**Indexed draws:** `RI::cmdSetIndexBuffer(cmd, buffer, offset, format)` binds a buffer of
16-bit (`IndexFormat::eUint16`) or 32-bit (`IndexFormat::eUint32`) indices. The buffer must
have `BufferUsage::eIndex`, and `offset` must be a multiple of the index size (2 or 4 bytes)
and less than the buffer size. It may be called inside or outside a section, and the buffer
stays set for the rest of the command list, across pipelines and sections, until the next
`cmdSetIndexBuffer`. `RI::cmdDrawIndexed(cmd, indexCount, instanceCount, firstIndex,
vertexOffset, firstInstance)` then draws `indexCount` indices starting at `firstIndex`,
repeated `instanceCount` times. Each vertex shader invocation receives `SV_VertexID` equal to
the index value: the shader still pulls its own vertex data, while the
index buffer defines which vertices form each primitive and lets the GPU reuse shaded vertices.
Index-buffer reads belong to `Stage::eVertex`: after writing indices with a copy or a shader,
order them with `cmdBarrier(cmd, Stage::eCopy, Stage::eVertex)` (or `Stage::eCompute` as the
source) before the draw.

**`firstVertex` and `vertexOffset` are not part of `SV_VertexID`**, and **`firstInstance` is
not part of `SV_InstanceID`**, on any backend ([P117](../design-notes/decisions.md#p117)). This
is D3D12's rule, and RI's SPIR-V compile rule (`-fvk-support-nonzero-base-vertex`,
`-fvk-support-nonzero-base-instance`) gives Vulkan the same behavior. A shader that needs an offset can take it from
[root data](../concepts/root-data.md), or read `SV_StartVertexLocation` and
`SV_StartInstanceLocation` (shader model 6.8) and add them: `SV_InstanceID +
SV_StartInstanceLocation` is the instance index counted from 0 at the buffer's start, the way
an indirect record's `firstInstance` selects per-instance data. Such a shader still needs RI's
compile rule on Vulkan; without it the offset is counted twice.

**Mesh draws** (requires `device.limits.meshShaders`): with a mesh pipeline set,
`RI::cmdDrawMesh(cmd, x, y, z)` launches `x * y * z` thread groups of the task shader, or of
the mesh shader if the pipeline has no task shader. A task shader launches mesh shader groups
using `DispatchMesh`, and mesh shaders output vertices and primitives directly using
`SetMeshOutputCounts`. When a pipeline has both shaders, the mesh shader's input payload must
match the task shader's output payload exactly (D3D12 rejects the pipeline otherwise, whereas
Vulkan does not check). A mesh shader without a task shader takes no payload.

## Signature

--8<-- "generated/signatures/RI.cmdDraw.md"

--8<-- "generated/signatures/RI.cmdSetIndexBuffer.md"

--8<-- "generated/signatures/RI.cmdDrawIndexed.md"

--8<-- "generated/signatures/RI.cmdDrawMesh.md"

## Example

```cpp
--8<-- "snippets/ri/textures.cpp:draw"
```

## The same in native code

=== "RI"

    ```cpp
    --8<-- "snippets/ri/textures.cpp:draw"
    ```

=== "Vulkan"

    ```cpp
    --8<-- "snippets/vulkan/textures.cpp:draw"
    ```

    What to watch for: the graphics bind point has its own pipeline and descriptor sets,
    separate from compute. Without vertex input, the pipeline's vertex input state is empty.

=== "D3D12"

    ```cpp
    --8<-- "snippets/d3d12/textures.cpp:draw"
    ```

    What to watch for: the graphics root signature and root constants are separate from
    compute (`SetGraphicsRoot*`). The exact topology is command-list state
    (`IASetPrimitiveTopology`); RI sets it from the pipeline at `cmdSetPipeline`.

## Rules and errors

- Call draw commands only inside a rendering section and with a graphics pipeline set. RI does
  not check for an open rendering section so that native rendering sections can contain RI
  draws; on Vulkan, the validation layer reports a draw recorded outside any section.
- The pipeline's attachment formats and sample count must match those of the open rendering
  section.
- In validation builds, `cmdSetIndexBuffer` reports a programmer error if the buffer lacks
  `BufferUsage::eIndex`, or if `offset` is not a multiple of the index size or is greater than
  or equal to `buffer.size`.
- For indirect draws, see [`cmdExecuteIndirect`](indirect.md).
- `cmdDrawMesh` launches at most `kMaxGroupsPerDimension` (65,535) groups per dimension and
  `kMaxMeshGroups` (2^22) groups in total on every backend
  ([P106](../design-notes/decisions.md#p106)); exceeding either limit is a **programmer error**
  in validation builds. Fold large counts with [`groupGrid`](../helpers/grid.md).

## Related decisions

- [P39](../design-notes/decisions.md#p39): vertex pulling, no vertex input.
- [P40](../design-notes/decisions.md#p40): rendering sections.
- [P38](../design-notes/decisions.md#p38): complete pipeline state up front.
- [P106](../design-notes/decisions.md#p106): group counts of mesh draws.
