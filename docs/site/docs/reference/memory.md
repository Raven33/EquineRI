---
symbols: [RI::allocateMemory, RI::freeMemory, RI::Memory, RI::MemoryKind]
---

# RI::allocateMemory, RI::freeMemory

## What it does

`RI::allocateMemory(device, kind, size)` reserves a **block of memory** of at least `size` bytes
with one of four [kinds](../concepts/memory.md). You then place resources—such as buffers
([`RI::createBuffer`](buffer.md)), textures, or acceleration structures—inside that block at offsets
you choose. `RI::freeMemory(device, memory)` releases the block back to the device.

Step by step, `allocateMemory`:

1. picks the native memory type (Vulkan, chosen when the device was created) or heap type
   (D3D12) for `kind`. If you pass a non-null fourth argument (`forResource`, as in
   `allocateMemory(device, kind, size, &requirements)`), Vulkan instead picks a native memory
   type of `kind` that **suits that resource**, because some drivers allow certain resources
   only in a subset of a kind's memory types (for example, RADV allows
   [indirect scratch](indirect.md) only in its 32-bit-addressable GPU memory types,
   [P98](../design-notes/decisions.md#p98)). On D3D12, `forResource` has
   no effect because resource heap tier 2 heaps hold any resource. Passing it is always safe:
   do so whenever the block is for one known resource, texture or buffer. A block shared by
   many resources takes the kind's default type, which suits ordinary buffers and textures;
2. allocates the block: `size` bytes on Vulkan (with `VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT` so
   buffers placed inside can have GPU addresses), or on D3D12 a heap whose size is
   `std::max<uint64>(size, 1)` rounded up to 4 MiB for `eGPU` (for MSAA texture placement) or
   64 KiB for the other kinds;
3. for every kind except `eGPU`, **maps** the block once for CPU access: `memory.mapped` holds
   its CPU pointer for the block's entire lifetime ([P33](../design-notes/decisions.md#p33)).
   For `eGPU`, `memory.mapped` is `nullptr`;
4. returns an `RI::Memory` containing `kind`, the requested `size`, and `mapped`.

Driver memory allocations are slow and limited in number. Allocate a few large blocks and place
many resources in each, rather than allocating one block per resource.

## Signature

--8<-- "generated/signatures/RI.allocateMemory.md"

--8<-- "generated/signatures/RI.freeMemory.md"

--8<-- "generated/signatures/RI.Memory.md"

--8<-- "generated/signatures/RI.MemoryKind.md"

## Example

```cpp
--8<-- "snippets/ri/compute.cpp:allocate-memory"
```

## The same in native code

=== "RI"

    ```cpp
    --8<-- "snippets/ri/compute.cpp:allocate-memory"
    ```

=== "Vulkan"

    ```cpp
    --8<-- "snippets/vulkan/compute.cpp:find-memory-type"
    ```

    ```cpp
    --8<-- "snippets/vulkan/compute.cpp:allocate-function"
    ```

    ```cpp
    --8<-- "snippets/vulkan/compute.cpp:allocate-memory"
    ```

    What to watch for: `VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT` is needed for any buffer in
    the block to have a GPU address. Drivers limit the number of allocations
    (`maxMemoryAllocationCount`, often 4096).

=== "D3D12"

    ```cpp
    --8<-- "snippets/d3d12/compute.cpp:allocate-function"
    ```

    ```cpp
    --8<-- "snippets/d3d12/compute.cpp:allocate-memory"
    ```

    What to watch for: in the canonical code above, the heap size is rounded up to 64 KiB and
    the heap allows only buffers (`D3D12_HEAP_FLAG_ALLOW_ONLY_BUFFERS`). RI's heaps accept
    both buffers and textures (`D3D12_HEAP_FLAG_ALLOW_ALL_BUFFERS_AND_TEXTURES`, resource heap
    tier 2), and RI aligns `eGPU` heaps to 4 MiB so MSAA textures can be placed in them.

## Rules and errors

- `eGPUUpload` needs ReBAR: check `device.limits.gpuUploadMemory`. Calling `allocateMemory`
  with `eGPUUpload` when it is `false` reports an **unsupported** error.
- Running out of host or device memory reports an **out of memory** error.
- On Vulkan, passing a `forResource` whose `MemoryRequirements` do not allow `kind` reports a
  **programmer error**.
- Free a block only after destroying every resource placed in it, and only after the GPU has
  finished using them (after their [timeline point](../concepts/timeline.md)).
- `freeMemory` resets `memory` to an empty struct. In validation builds, passing freed memory,
  default-constructed memory, or memory from another device is a **programmer error**.
- On Vulkan, placing a resource in memory whose native type it does not allow is a
  **programmer error** for a buffer (validation builds) and an **unsupported** error for a
  texture (every build). `requirements.kinds` lists the kinds that can hold the
  resource; pass `&requirements` as the fourth argument to `allocateMemory` when the kind's
  default type does not fit.
- On D3D12, the underlying heap size is `std::max<uint64>(size, 1)` rounded up to 4 MiB for
  `eGPU` and 64 KiB for the other kinds, while `memory.size` stores the `size` you asked for.

## Related decisions

- [P31](../design-notes/decisions.md#p31): you allocate memory and place resources in it.
- [P32](../design-notes/decisions.md#p32): the four memory kinds.
- [P33](../design-notes/decisions.md#p33): CPU-visible kinds stay mapped; coherent memory.
- [P61](../design-notes/decisions.md#p61): GPU addresses for every buffer.
- [P94](../design-notes/decisions.md#p94): how memory types are chosen on Vulkan.
