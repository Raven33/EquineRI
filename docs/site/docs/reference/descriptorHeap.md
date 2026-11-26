---
symbols: [RI::createDescriptorHeap, RI::destroyDescriptorHeap, RI::DescriptorHeap, RI::DescriptorHeapDesc]
---

# RI::createDescriptorHeap, RI::destroyDescriptorHeap

## What it does

A **descriptor heap** holds two descriptor arrays that bindless shaders index by slot: one
for resource views (`ResourceDescriptorHeap[slot]`) and one for samplers
(`SamplerDescriptorHeap[slot]`). `RI::createDescriptorHeap(device, desc)` creates a heap
with `desc.resourceCount` resource slots (for buffer views, texture views, and acceleration
structures) and `desc.samplerCount` sampler slots
([P59](../design-notes/decisions.md#p59)). All slots start empty; you fill resource slots
with [`RI::writeDescriptors`](writeDescriptors.md), fill sampler slots with
[`RI::writeSamplers`](writeSamplers.md), and bind the heap to a command list with
[`RI::cmdSetHeap`](cmdSetHeap.md).

How the heap works on each backend, and why, is explained in
[Descriptor heaps and bindless](../concepts/descriptors.md).

Most programs create **one heap** for the entire run and manage slots within it. Switching
heaps in the middle of a command list is allowed, though it can be costly on some GPUs.

## Signature

--8<-- "generated/signatures/RI.createDescriptorHeap.md"

--8<-- "generated/signatures/RI.destroyDescriptorHeap.md"

--8<-- "generated/signatures/RI.DescriptorHeap.md"

--8<-- "generated/signatures/RI.DescriptorHeapDesc.md"

## Example

```cpp
--8<-- "snippets/ri/compute.cpp:create-heap"
```

## The same in native code

=== "RI"

    ```cpp
    --8<-- "snippets/ri/compute.cpp:create-heap"
    ```

=== "Vulkan"

    To emulate a resource heap in Vulkan, create a descriptor set layout (once per device in
    RI), a descriptor pool, and one descriptor set of the chosen size:

    ```cpp
    --8<-- "snippets/vulkan/compute.cpp:set-layout"
    ```

    ```cpp
    --8<-- "snippets/vulkan/compute.cpp:create-heap"
    ```

    What to watch for: the binding, the set layout, and the descriptor pool must all enable
    update-after-bind, and the mutable descriptor type list
    (`VkMutableDescriptorTypeCreateInfoEXT`) must be passed to both the layout and the pool.
    To support samplers as well, RI allocates a second descriptor set (set 1) for them.

=== "D3D12"

    ```cpp
    --8<-- "snippets/d3d12/compute.cpp:create-heap"
    ```

    What to watch for: only one shader-visible heap of each type can be bound to a command
    list at a time, and a shader-visible `CBV_SRV_UAV` heap is limited to 1,000,000
    descriptors (2,048 for a `SAMPLER` heap).

## Rules and errors

- `desc.resourceCount` must not exceed
  [`device.limits`](DeviceLimits.md)`.maxResourceDescriptors`, and `desc.samplerCount` must
  not exceed `device.limits.maxSamplerDescriptors`. Exceeding either limit reports a
  **programmer error** in every build. These limits are at most 1,000,000 resource
  descriptors and 2,048 sampler descriptors (matching D3D12's shader-visible heap limits),
  or lower if the GPU supports fewer.
- A count of 0 is allowed for either `resourceCount` or `samplerCount`. RI still allocates
  one slot internally because some drivers reject empty arrays, but the corresponding field
  on `DescriptorHeap` (`resourceCount` or `samplerCount`) stays 0, so every slot index is
  out of range.
- Destroy a heap only after all GPU work that uses it has finished (after its
  [timeline point](../concepts/timeline.md) has been reached). `RI::destroyDescriptorHeap`
  resets `heap` to its default empty state.

## Related decisions

- [P59](../design-notes/decisions.md#p59): you create heaps with sizes you choose, within
  device limits.
- [P42](../design-notes/decisions.md#p42): you choose which slot each descriptor is written
  to; RI does not allocate slots.
- [P94](../design-notes/decisions.md#p94): how Vulkan emulates descriptor heaps using
  mutable descriptor sets, and the heap limits.
