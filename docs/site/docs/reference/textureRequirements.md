---
symbols: [RI::textureRequirements, RI::fits]
---

# RI::textureRequirements, RI::fits

## What it does

Before you place a texture in a memory block, you need to know **how many bytes** it takes,
**what alignment** its offset requires, and **which memory kinds** can hold it. All three
depend on the GPU and on the whole `TextureDesc` (shape, dimensions, mip levels, samples,
format, usage, and view formats). `RI::textureRequirements(device, desc)` queries the driver
and returns these values without creating a texture ([P58](../design-notes/decisions.md#p58)).

The returned [`MemoryRequirements`](bufferRequirements.md) struct has three public fields:

- `size` and `alignment`: place the texture at an offset that is a multiple of `alignment`,
  with at least `size` bytes available from that offset.
- `kinds`: a bitmask with one bit per [memory kind](../concepts/memory.md) that can hold the
  texture. Test a kind with `RI::fits(requirements, kind)`.

In practice, textures usually fit `eGPU` memory only (on D3D12, `eGPU` is the only kind
allowed). Allocate `eGPU` blocks for textures, and upload texels through a staging buffer in
`eUpload` memory ([copies](copies.md), or the [transfer helpers](../helpers/transfers.md)).

## Signature

--8<-- "generated/signatures/RI.textureRequirements.md"

--8<-- "generated/signatures/RI.fits.md"

--8<-- "generated/signatures/RI.MemoryRequirements.md"

## Example

Three textures side by side in one block:

```cpp
--8<-- "snippets/ri/textures.cpp:requirements"
```

## The same in native code

=== "RI"

    ```cpp
    --8<-- "snippets/ri/textures.cpp:requirements"
    ```

=== "Vulkan"

    ```cpp
    --8<-- "snippets/vulkan/textures.cpp:requirements"
    ```

    What to watch for: `memoryTypeBits` lists the native memory **types** that accept the
    image; RI maps them to memory kinds. In native Vulkan, when buffers and optimal-tiling
    images share one memory block, Vulkan requires at least `bufferImageGranularity` bytes
    between them (a device limit).

=== "D3D12"

    ```cpp
    --8<-- "snippets/d3d12/textures.cpp:requirements"
    ```

    What to watch for: placed textures are aligned to 64 KiB, and MSAA textures are aligned to
    4 MiB. Passing several resource descriptions to `GetResourceAllocationInfo2` at once returns
    both the total size and each resource's offset in a shared block. Textures can live in
    `DEFAULT` heaps only.

## Rules and errors

- Calling `createTexture` with a memory block whose kind is not in `kinds` reports an
  **unsupported** error in all builds: for example, `createTexture: this eRGBA8Unorm texture
  cannot be placed in this memory kind on '<GPU>' (check textureRequirements(...).kinds;
  allocateMemory(device, kind, size, &requirements) picks a type that fits)` on Vulkan, or
  `createTexture: textures need eGPU memory on D3D12` on D3D12.
- In validation builds, placing a texture at an offset that is not a multiple of `alignment`,
  or in a block without `size` bytes free from `offset`, reports a **programmer error** (for
  example, `createTexture: placing the texture in memory: offset ... is not a multiple of the
  required alignment ...`).
- On Vulkan, RI raises `alignment` to at least the device's `bufferImageGranularity` and
  rounds `size` up to a multiple of it, so buffers and textures can share one `eGPU` block
  when placed using `MemoryRequirements::size` and `alignment`.
- MSAA textures require 4 MiB alignment on D3D12; RI allocates `eGPU` memory blocks on D3D12
  with 4 MiB heap alignment so any texture fits.

## Related decisions

- [P58](../design-notes/decisions.md#p58): (1) a memory-requirements query per resource
  description, with compatible memory kinds.
- [P31](../design-notes/decisions.md#p31): placed resources.
- [P32](../design-notes/decisions.md#p32): memory kinds.
