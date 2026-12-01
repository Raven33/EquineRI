---
symbols: [RI::createBuffer, RI::destroyBuffer, RI::Buffer, RI::BufferDesc, RI::BufferUsage]
---

# RI::createBuffer, RI::destroyBuffer

## What it does

A **buffer** is a range of GPU-accessible memory with no pixel format: shaders can read or
write it as structured elements, raw bytes, or constant data, and copy commands can transfer
bytes between buffers.

`RI::createBuffer(device, memory, offset, desc)` creates a buffer of `desc.size` bytes
**placed** in `memory` at `offset` ([P31](../design-notes/decisions.md#p31)). It allocates
no device memory itself; the buffer's bytes live inside `memory`. Query the required size,
alignment, and allowed memory kinds first with
[`RI::bufferRequirements`](bufferRequirements.md).
`RI::destroyBuffer(device, buffer)` destroys the buffer without freeing `memory`.

The returned `RI::Buffer` exposes public fields you can read directly:

- `size` and `usage`: copied from `desc`;
- `gpuAddress`: the buffer's 64-bit GPU virtual address, always available ([P61](../design-notes/decisions.md#p61));
- `mapped`: the buffer's CPU pointer (`memory.mapped + offset`), or `nullptr` when `memory`
  is `RI::MemoryKind::eGPU`.

The **usage flags** (`RI::BufferUsage`) declare how the buffer will be used
([P58](../design-notes/decisions.md#p58)). Set every flag you need and omit the rest, because
unused flags can reduce performance on some GPUs.

| `BufferUsage` | Lets you | Vulkan usage | D3D12 |
|---|---|---|---|
| `eRead` | write a [`ReadView`](writeDescriptors.md) (`StructuredBuffer`, `ByteAddressBuffer`) | `STORAGE_BUFFER` | - |
| `eReadWrite` | write a [`ReadWriteView`](writeDescriptors.md) (`RWStructuredBuffer`, `RWByteAddressBuffer`) | `STORAGE_BUFFER` | `ALLOW_UNORDERED_ACCESS` |
| `eConstant` | write a [`ConstantBufferView`](writeDescriptors.md) (`ConstantBuffer<T>`) | `UNIFORM_BUFFER` | - |
| `eCopySrc` / `eCopyDst` | copy from or to the buffer ([`cmdCopyBuffer`](cmdCopyBuffer.md), [copies](copies.md)); `eCopyDst` also enables [`cmdClearBuffer`](cmdClear.md), [`cmdWriteSmallData`](cmdWriteSmallData.md), and [`cmdResolveQueries`](queries.md) | `TRANSFER_SRC` / `TRANSFER_DST` | `ALLOW_UNORDERED_ACCESS` for `eCopyDst` in `eGPU` / `eGPUUpload` |
| `eIndirect` | read indirect arguments or counts from it ([indirect](indirect.md)) | `INDIRECT_BUFFER` | - |
| `eIndex` | bind it as an index buffer ([`cmdDrawIndexed`](cmdDraw.md)) | `INDEX_BUFFER` | - |
| `eAccelerationStructureInput` | pass vertices, indices, or instances to an acceleration-structure build ([raytracing](raytracing.md)) | `ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_KHR` | - |
| `eIndirectScratch` | use it as driver scratch memory for [`cmdExecuteIndirectWithRootData`](indirect.md) | `PREPROCESS_BUFFER_EXT` (`VkBufferUsageFlags2`) | - |

On Vulkan, every buffer also receives `VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT` so its GPU
address is always valid. Combine flags with `|`.

## Signature

--8<-- "generated/signatures/RI.createBuffer.md"

--8<-- "generated/signatures/RI.destroyBuffer.md"

--8<-- "generated/signatures/RI.Buffer.md"

--8<-- "generated/signatures/RI.BufferDesc.md"

--8<-- "generated/signatures/RI.BufferUsage.md"

## Example

```cpp
--8<-- "snippets/ri/compute.cpp:create-buffers"
```

Writing through a mapped buffer:

```cpp
--8<-- "snippets/ri/compute.cpp:write-mapped"
```

## The same in native code

=== "RI"

    ```cpp
    --8<-- "snippets/ri/compute.cpp:create-buffers"
    ```

=== "Vulkan"

    ```cpp
    --8<-- "snippets/vulkan/compute.cpp:create-buffer-function"
    ```

    ```cpp
    --8<-- "snippets/vulkan/compute.cpp:create-buffers"
    ```

    What to watch for: Vulkan creates a buffer unbound and binds it to memory once with
    `vkBindBufferMemory`. For `vkGetBufferDeviceAddress` to work, the buffer must be created
    with `VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT` and the memory must be allocated with
    `VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT`.

=== "D3D12"

    ```cpp
    --8<-- "snippets/d3d12/compute.cpp:buffer-desc"
    ```

    ```cpp
    --8<-- "snippets/d3d12/compute.cpp:create-buffer-function"
    ```

    ```cpp
    --8<-- "snippets/d3d12/compute.cpp:create-buffers"
    ```

    What to watch for: `CreatePlacedResource2` (with enhanced barriers) takes an initial
    *layout*; buffers have no layouts, so it takes `D3D12_BARRIER_LAYOUT_UNDEFINED` and stays
    in that state.

## Rules and errors

- `offset` must be a multiple of the alignment returned by
  [`bufferRequirements`](bufferRequirements.md), and the required `size` starting at `offset`
  must fit inside `memory`. On Vulkan, `memory`'s native type must also allow the buffer (pass
  `&requirements` to [`allocateMemory`](memory.md) when the kind's default type does not). In
  validation builds, violating any of these rules or passing a freed `RI::Memory` is a
  **programmer error**.
- On Vulkan, `BufferUsage::eAccelerationStructureInput` requires `DeviceLimits::rayTracing`,
  and `BufferUsage::eIndirectScratch` requires `DeviceLimits::indirectRootData`; calling
  `createBuffer` without the required feature reports an **unsupported** error.
- Destroy a buffer only after the GPU has finished all work that uses it (once its
  [timeline point](../concepts/timeline.md) is reached), and before freeing `memory`.
- `destroyBuffer` resets the passed `RI::Buffer` struct to its default empty state. Because
  `RI::Buffer` is a thin handle-like value, copies still refer to the same buffer
  ([P81](../design-notes/decisions.md#p81)). In validation builds, using any copy of a
  destroyed buffer (in a command, descriptor write, or `destroyBuffer`) is a **programmer
  error**:
  `this buffer 'particles' was destroyed (object #42)` for a buffer named `particles`, or
  `this buffer was destroyed or belongs to another device (object #42)` without a name.
- Two buffers may share memory (aliasing) if they are never used at the same time.
- A constant buffer's size should be a multiple of 256 bytes: a `ConstantBufferView` covers
  a range rounded up to 256 bytes, and the rounded range must fit in the buffer
  ([writeDescriptors](writeDescriptors.md#rules-and-errors)).

## Related decisions

- [P31](../design-notes/decisions.md#p31): buffers are placed in user memory.
- [P58](../design-notes/decisions.md#p58): explicit usage flags.
- [P61](../design-notes/decisions.md#p61): every buffer has a GPU address.
- [P81](../design-notes/decisions.md#p81), [P82](../design-notes/decisions.md#p82): thin
  values with public fields.
