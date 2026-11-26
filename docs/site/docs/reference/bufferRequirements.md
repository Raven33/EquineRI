---
symbols: [RI::bufferRequirements, RI::MemoryRequirements]
---

# RI::bufferRequirements

## What it does

Before you place a buffer in a memory block, you need to know **how many bytes** it takes and
**at what alignment** its offset must be. Both depend on the GPU and on the buffer's usage, so
RI asks the driver: `RI::bufferRequirements(device, desc)` returns them for a `BufferDesc`
without creating a buffer ([P58](../design-notes/decisions.md#p58)).

Use the returned `MemoryRequirements` to size memory blocks and to choose offsets: each buffer's
offset must be a multiple of `alignment`, and `size` bytes starting at that offset must fit in
the block.

The returned struct also includes `kinds`, a bitmask with one bit per
[memory kind](../concepts/memory.md) that can hold the resource, which you can test with
[`RI::fits`](textureRequirements.md). Every buffer fits every memory kind the device supports;
`kinds` matters mainly for textures ([`textureRequirements`](textureRequirements.md)), which
usually fit `eGPU` only.

## Signature

--8<-- "generated/signatures/RI.bufferRequirements.md"

--8<-- "generated/signatures/RI.MemoryRequirements.md"

## Example

```cpp
--8<-- "snippets/ri/compute.cpp:requirements"
```

with a small helper:

```cpp
--8<-- "snippets/ri/compute.cpp:align-up"
```

## The same in native code

=== "RI"

    ```cpp
    --8<-- "snippets/ri/compute.cpp:requirements"
    ```

=== "Vulkan"

    ```cpp
    --8<-- "snippets/vulkan/compute.cpp:requirements"
    ```

    What to watch for: before Vulkan 1.3, you had to create the buffer first and call
    `vkGetBufferMemoryRequirements` instead of `vkGetDeviceBufferMemoryRequirements`. The
    returned `memoryTypeBits` field lists the native memory types the buffer accepts.

=== "D3D12"

    ```cpp
    --8<-- "snippets/d3d12/compute.cpp:requirements"
    ```

    What to watch for: placed buffers are aligned to 64 KiB
    (`D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT`), and their size is rounded up to a multiple
    of 64 KiB.

## Rules and errors

- Lay out a memory block using the returned `MemoryRequirements::size` and `alignment`, never
  `desc.size`: the next buffer's offset is the previous offset plus the previous buffer's
  returned `size`, rounded up to the next buffer's `alignment`. [`createBuffer`](buffer.md)
  checks placement against `MemoryRequirements::size`, not `desc.size`.
- Typical values: on D3D12, `size` and `alignment` are multiples of 64 KiB for every buffer. On
  Vulkan, RI raises `alignment` to at least the device's `bufferImageGranularity` and rounds
  `size` up to a multiple of it so that buffers and textures can share a block without further
  care (for example, 1 byte on AMD or 1 KiB on NVIDIA, where a 72-byte buffer takes 1024 bytes).
- In validation builds, [`createBuffer`](buffer.md) checks placement: an offset that is not a
  multiple of `alignment`, or a buffer whose `MemoryRequirements::size` does not fit in the
  block, is a **programmer error** (for example, `createBuffer: placing the buffer in memory:
  offset 100 is not a multiple of the required alignment 256`).
- On Vulkan, passing `BufferUsage::eAccelerationStructureInput` without
  `DeviceLimits::rayTracing` or `BufferUsage::eIndirectScratch` without
  `DeviceLimits::indirectRootData` reports an **unsupported** error.

## Related decisions

- [P58](../design-notes/decisions.md#p58): a memory-requirements query per resource
  description.
- [P31](../design-notes/decisions.md#p31): placed resources.
