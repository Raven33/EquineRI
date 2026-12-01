---
symbols: [RI::cmdSetPipeline]
---

# RI::cmdSetPipeline

## What it does

`RI::cmdSetPipeline(cmd, pipeline)` selects the pipeline that subsequent commands run: a
[compute pipeline](pipeline.md) for [`cmdDispatch`](cmdDispatch.md), or a
[graphics pipeline](graphicsPipeline.md) for [`cmdDraw`](cmdDraw.md) inside a
[rendering section](../concepts/rendering.md). On D3D12, only one pipeline is active at a time
(graphics and compute share one slot), so after a dispatch you must set a graphics pipeline
again before drawing, and after a draw you must set a compute pipeline again before
dispatching.

The call also updates the active pipeline layout when it changes (setting the root signature on
D3D12, or rebinding the descriptor heap sets on Vulkan) and records the pipeline's
`rootDataSize` so [`cmdSetRootData`](cmdSetRootData.md) can validate the size. For a graphics pipeline, it also
applies the pipeline's `stencil.reference` unless
[`cmdSetStencilReference`](cmdSetViewport.md) has already overridden it in the current
rendering section ([P104](../design-notes/decisions.md#p104)).

You can switch pipelines as often as needed within a command list. After switching, call
[`cmdSetRootData`](cmdSetRootData.md) again if the new pipeline uses root data, because each
pipeline expects its own root data.

## Signature

--8<-- "generated/signatures/RI.cmdSetPipeline.md"

## Example

```cpp
--8<-- "snippets/ri/compute.cpp:set-state"
```

## The same in native code

=== "RI"

    ```cpp
    --8<-- "snippets/ri/compute.cpp:set-state"
    ```

=== "Vulkan"

    ```cpp
    --8<-- "snippets/vulkan/compute.cpp:set-pipeline"
    ```

    What to watch for: binding a pipeline does not bind its descriptor sets or push constants;
    those are bound separately using a `VkPipelineLayout` that is compatible with the
    pipeline's layout.

=== "D3D12"

    ```cpp
    --8<-- "snippets/d3d12/compute.cpp:set-pipeline"
    ```

    What to watch for: the root signature and the pipeline state are set in separate calls.
    Setting a root signature invalidates the current root arguments (such as root constants),
    so RI sets a new root signature only when it differs from the current one.

## Rules and errors

- **Set the heap first**: [`cmdSetHeap`](cmdSetHeap.md) must come before `cmdSetPipeline` in
  each recording, on every backend ([P94](../design-notes/decisions.md#p94)). In validation
  builds, a pipeline set with no heap is a **programmer error**: `cmdSetPipeline: set a
  descriptor heap with cmdSetHeap first (D3D12 needs the heaps bound before a root signature
  that indexes them)`.
- In validation builds, a destroyed pipeline is a **programmer error**.
- In a read-only depth section ([P75](../design-notes/decisions.md#p75)), a pipeline that
  writes depth is a **programmer error** in validation builds: `cmdSetPipeline: the pipeline
  writes depth, but the rendering section's depth is read-only (P75)`. A pipeline writes depth
  whenever `depth.write` is `true`, even with `depth.test` off, since RI then tests with
  `CompareOp::eAlways`.

## Related decisions

- [P38](../design-notes/decisions.md#p38): pipelines are created up front, never during
  recording.
- [P70](../design-notes/decisions.md#p70): RI rebinds its implicit state (heap sets) when the
  layout changes.
- [P94](../design-notes/decisions.md#p94): heap before pipeline.
- [P104](../design-notes/decisions.md#p104): `cmdSetPipeline` applies the pipeline's
  `stencil.reference` unless `cmdSetStencilReference` has overridden it in the section.
