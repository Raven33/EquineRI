---
symbols: [RI::writeDescriptors, RI::DescriptorWrite, RI::Descriptor, RI::ReadView, RI::ReadWriteView, RI::ConstantBufferView, RI::kWholeSize, RI::kMaxBufferViewElements]
---

# RI::writeDescriptors

## What it does

`RI::writeDescriptors(device, heap, writes)` writes a list of descriptors into the resource slots of an
[`RI::DescriptorHeap`](descriptorHeap.md). Each `RI::DescriptorWrite` names a **slot** and a **descriptor**, which is
one of `RI::ReadView`, `RI::ReadWriteView`, `RI::ConstantBufferView`, or
`RI::AccelerationStructureView` ([P87](../design-notes/decisions.md#p87); see
[ray tracing](raytracing.md) for acceleration structures). `ReadView` and `ReadWriteView` name
either a **texture view** (`.texture`) or a **buffer range** (`.buffer`); `ConstantBufferView`
names a buffer range.

| View | Shader type | Usage needed |
|---|---|---|
| `RI::ReadView{.texture = view}` | `Texture2D<T>`, `Texture2DArray<T>`, `Texture2DMS<T>` | `TextureUsage::eSampled` |
| `RI::ReadWriteView{.texture = view}` | `RWTexture2D<T>`, `RWTexture2DArray<T>` | `TextureUsage::eStorage` |
| `RI::ReadView{.buffer = buffer}` | `StructuredBuffer<T>`, `ByteAddressBuffer` | `BufferUsage::eRead` |
| `RI::ReadWriteView{.buffer = buffer}` | `RWStructuredBuffer<T>`, `RWByteAddressBuffer` | `BufferUsage::eReadWrite` |
| `RI::ConstantBufferView` | `ConstantBuffer<T>` | `BufferUsage::eConstant` |

A texture view comes either from `texture.view` (the whole texture) or from
[`createView`](view.md) (a mip range, a layer range, another format, or one aspect). Set either
`.texture` or `.buffer`, not both: when `.texture` holds a view, the buffer fields are ignored.
You do not pass a texture layout, because RI tracks each texture's layout internally
([P16](../design-notes/decisions.md#p16)).

Each buffer view covers a byte range of a buffer: `offset` and `size` in bytes, where the default
`size` of `RI::kWholeSize` extends to the end of the buffer. `ReadView` and `ReadWriteView` also
take a `stride`: the element size in bytes for a structured buffer, or `0` for a raw
(`ByteAddressBuffer` or `RWByteAddressBuffer`) view.

The writes **take effect immediately**: there is no separate commit step. Pass either a braced list
(for a single write, pass a one-element list) or a `std::span` built at run time, such as a
`std::vector` ([P94](../design-notes/decisions.md#p94)).

## Signature

--8<-- "generated/signatures/RI.writeDescriptors.md"

--8<-- "generated/signatures/RI.DescriptorWrite.md"

--8<-- "generated/signatures/RI.Descriptor.md"

--8<-- "generated/signatures/RI.ReadView.md"

--8<-- "generated/signatures/RI.ReadWriteView.md"

--8<-- "generated/signatures/RI.ConstantBufferView.md"

--8<-- "generated/signatures/RI.kWholeSize.md"

## Example

```cpp
--8<-- "snippets/ri/compute.cpp:write-descriptors"
```

A list built at run time, with a view of part of a buffer:

```cpp
--8<-- "snippets/ri/compute.cpp:write-descriptors-span"
```

Texture views:

```cpp
--8<-- "snippets/ri/textures.cpp:write-descriptors"
```

In the shader, the slot comes from root data:

```hlsl
--8<-- "snippets/hlsl/doc_compute.hlsl:heap-access"
```

## The same in native code

=== "RI"

    ```cpp
    --8<-- "snippets/ri/compute.cpp:write-descriptors"
    ```

=== "Vulkan"

    ```cpp
    --8<-- "snippets/vulkan/compute.cpp:write-descriptors"
    ```

    What to watch for: in SPIR-V, read-only and read-write structured buffers are both
    *storage buffers*; constant buffers are *uniform buffers*. Because RI's resource heap uses
    mutable descriptors, each `VkWriteDescriptorSet` specifies the concrete `VkDescriptorType`.
    RI writes the whole list with **one** `vkUpdateDescriptorSets` call.

    Texture descriptors are *sampled images* and *storage images*, and they name the layout
    the image is in when the shader reads it:

    ```cpp
    --8<-- "snippets/vulkan/textures.cpp:write-descriptors"
    ```

=== "D3D12"

    ```cpp
    --8<-- "snippets/d3d12/compute.cpp:write-descriptors"
    ```

    What to watch for: buffer views count **elements**, not bytes: `FirstElement` and
    `NumElements` in units of `StructureByteStride`, or of 4 bytes for raw views
    (`R32_TYPELESS` with the `RAW` flag). Constant buffer views are addressed by GPU address
    and sized in 256-byte blocks. RI makes one call per write.

    Texture descriptors are shader-resource and unordered-access views of the texture, in the
    view's format (for a depth texture, the shader-readable format of the same bits):

    ```cpp
    --8<-- "snippets/d3d12/textures.cpp:write-descriptors"
    ```

## Rules and errors

All of the following are checked in validation builds (**programmer error**):

- The **slot** must be inside the heap (`slot 8 is outside the resource heap (it has 8 slots)`).
- **Read and read-write buffer views** must fit in the buffer, be non-empty, start at an
  `offset` that is a multiple of 16 bytes and of the element size (`stride`, or 4 bytes for raw
  views), and have a `size` that covers whole elements.
- **Constant buffer views** must start at an `offset` that is a multiple of 256 bytes. Both
  backends round `size` up to a multiple of 256 bytes, and the rounded range must fit in the
  buffer, so size constant buffers in multiples of 256 bytes.
- A read or read-write buffer view covers at most `kMaxBufferViewElements` (`2^27`) elements on
  every backend ([P106](../design-notes/decisions.md#p106)), which is D3D12's limit (512 MiB
  for a raw view). It also covers at most `DeviceLimits::maxBufferViewSize` bytes, and a
  constant view covers at most `DeviceLimits::maxConstantViewSize` bytes (64 KiB, or less on
  some Vulkan GPUs). For larger ranges, use several views in separate slots.
- The heap and the referenced buffer, texture, or acceleration structure must be alive (not
  destroyed).

Texture views:

- Shaders cannot read a view that has both depth and stencil aspects; create a view with
  `Aspect::eDepth` or `Aspect::eStencil` (**programmer error** on Vulkan).
- A `ReadWriteView` requires a format the GPU can store to; sRGB formats cannot be used
  (check [`formatSupported`](formatSupported.md) with `TextureUsage::eStorage`).
- A view of a multi-layer texture (`layers > 1`) is accessed as `Texture2DArray` or
  `RWTexture2DArray`, a multisampled view as `Texture2DMS` (or `Texture2DMSArray` when
  `layers > 1`), and a 3D texture view as `Texture3D` or `RWTexture3D`; for cube textures,
  whole-cube `ReadView`s read as `TextureCube` or `TextureCubeArray`, while partial views and
  `ReadWriteView`s use 2D arrays (see [shapes](texture.md#shapes)).

Also:

- Never overwrite a slot that GPU work still in flight may read; wait for its
  [timeline point](../concepts/timeline.md) first ([P59](../design-notes/decisions.md#p59)).
- Samplers go into the sampler heap with [`writeSamplers`](writeSamplers.md).

## Related decisions

- [P87](../design-notes/decisions.md#p87): descriptor kinds named by access; `.texture` and
  `.buffer`.
- [P73](../design-notes/decisions.md#p73): texture views.
- [P42](../design-notes/decisions.md#p42): you choose the slots.
- [P59](../design-notes/decisions.md#p59): writes take effect immediately; never overwrite a
  slot in use.
- [P94](../design-notes/decisions.md#p94): the batching form and the view alignment rule.
