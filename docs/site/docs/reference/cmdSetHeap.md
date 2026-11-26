---
symbols: [RI::cmdSetHeap]
---

# RI::cmdSetHeap

## What it does

`RI::cmdSetHeap(cmd, heap)` binds a [descriptor heap](descriptorHeap.md) to `cmd` so that
shaders in subsequent draws and dispatches on that command list can index it (via
`ResourceDescriptorHeap[slot]` or `SamplerDescriptorHeap[slot]`).

Call `cmdSetHeap` **before the first [`cmdSetPipeline`](cmdSetPipeline.md)** in each
recording; you normally only need to call it once per recording. The heap stays set when you
change pipelines: RI rebinds whatever the backend needs
([P70](../design-notes/decisions.md#p70): RI keeps its own implicit state).

## Signature

--8<-- "generated/signatures/RI.cmdSetHeap.md"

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
    --8<-- "snippets/vulkan/compute.cpp:set-heap"
    ```

    What to watch for: `vkCmdBindDescriptorSets` takes a `VkPipelineLayout`. Pipeline
    layouts that differ in push-constant size are not compatible, so RI rebinds the heap's
    descriptor sets whenever a pipeline with a different layout is set.

=== "D3D12"

    ```cpp
    --8<-- "snippets/d3d12/compute.cpp:set-heap"
    ```

    What to watch for: `SetDescriptorHeaps` takes both heaps (resource views and samplers)
    in one call, and must be called before `SetComputeRootSignature` or
    `SetGraphicsRootSignature` for any root signature that indexes the heaps directly.

## Rules and errors

- **The heap comes before the pipeline**, on every backend. D3D12 requires descriptor heaps
  to be bound before any root signature that indexes them directly (with
  `D3D12_ROOT_SIGNATURE_FLAG_CBV_SRV_UAV_HEAP_DIRECTLY_INDEXED` or
  `D3D12_ROOT_SIGNATURE_FLAG_SAMPLER_HEAP_DIRECTLY_INDEXED`), so RI enforces this order on
  every backend ([P94](../design-notes/decisions.md#p94)). In validation builds, calling
  `cmdSetPipeline` without a heap set is a **programmer error**: `cmdSetPipeline: set a
  descriptor heap with cmdSetHeap first (D3D12 needs the heaps bound before a root signature
  that indexes them)`.
- Switching to another heap later in the same command list is allowed. When you do, RI
  rebinds any active compute or graphics root signatures on D3D12, or binds the new heap's
  descriptor sets for any active pipeline layouts on Vulkan, so the new heap takes effect.
- In validation builds, passing a destroyed `heap` is a **programmer error**.

## Related decisions

- [P59](../design-notes/decisions.md#p59): user-created descriptor heaps and slot management.
- [P70](../design-notes/decisions.md#p70): RI tracks and restores its implicit state (bound
  heaps and layouts).
- [P94](../design-notes/decisions.md#p94): why the heap must be set before the pipeline, and
  how Vulkan maps heaps to descriptor sets.
