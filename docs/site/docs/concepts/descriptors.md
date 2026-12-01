# Descriptor heaps and bindless

## What a descriptor is

A shader cannot use a raw pointer by itself to access a buffer or texture view. Instead, it
accesses a resource through a **descriptor**: a small GPU record that says where the resource
is, how big it is, and how the shader may use it (read-only, read-write, or as a constant
buffer). RI names descriptor types by how the shader accesses them
([P87](../design-notes/decisions.md#p87)):

| RI | HLSL | D3D12 | Vulkan |
|---|---|---|---|
| `RI::ReadView` | `StructuredBuffer`, `ByteAddressBuffer` | SRV | storage buffer |
| `RI::ReadWriteView` | `RWStructuredBuffer`, `RWByteAddressBuffer` | UAV | storage buffer |
| `RI::ConstantBufferView` | `ConstantBuffer<T>` | CBV | uniform buffer |

`ReadView` and `ReadWriteView` can also hold a `TextureView` (covered on the
[textures](textures.md) page), and samplers have their own heap slots (covered in
[`writeSamplers`](../reference/writeSamplers.md)).

## Bindless: one heap, slots you choose

RI is **bindless** ([P6](../design-notes/decisions.md#p6)). Instead of binding each resource
to a numbered register before a draw or dispatch, you keep one large array of descriptors, the
**descriptor heap**, and the shader picks the one it wants by index:

```hlsl
--8<-- "snippets/hlsl/doc_compute.hlsl:heap-access"
```

`ResourceDescriptorHeap` is HLSL's name for the heap (shader model 6.6). The slots usually
arrive through [root data](root-data.md), as here, or are read from another buffer.

On the C++ side, you create a descriptor heap with sizes you choose (`resourceCount` and
`samplerCount`), within `device.limits.maxResourceDescriptors` and
`device.limits.maxSamplerDescriptors` ([`DeviceLimits`](../reference/DeviceLimits.md),
[P59](../design-notes/decisions.md#p59)):

```cpp
--8<-- "snippets/ri/compute.cpp:create-heap"
```

You then **write descriptors into slots you choose** ([P42](../design-notes/decisions.md#p42)).
RI never assigns slots for you; automatic slot assignment belongs in a helper built on top
of RI.

```cpp
--8<-- "snippets/ri/compute.cpp:write-descriptors"
```

A `DescriptorHeap` is a pair of arrays, matching D3D12's two shader-visible heap types: one
array for resource views (`resourceCount` slots, written with `writeDescriptors`,
`ResourceDescriptorHeap` in HLSL) and one for samplers (`samplerCount` slots, written with
`writeSamplers`, `SamplerDescriptorHeap` in HLSL).

## Rules

- **Writes take effect at once.** Descriptor writes update the heap immediately; there is no
  per-frame buffering. Never overwrite a slot that in-flight GPU work may still read: wait for
  that work's [timeline point](timeline.md) first, just as you do before destroying a resource
  ([P59](../design-notes/decisions.md#p59)).
- **Set the heap before the pipeline.** In a command list, call
  [`cmdSetHeap`](../reference/cmdSetHeap.md) before
  [`cmdSetPipeline`](../reference/cmdSetPipeline.md). D3D12 requires the descriptor heaps to be
  bound before a root signature that indexes them
  (`D3D12_ROOT_SIGNATURE_FLAG_CBV_SRV_UAV_HEAP_DIRECTLY_INDEXED` and
  `D3D12_ROOT_SIGNATURE_FLAG_SAMPLER_HEAP_DIRECTLY_INDEXED`), so RI enforces this order on
  every backend and checks it in validation builds ([P94](../design-notes/decisions.md#p94)).
- **View alignment.** Both backends enforce the same alignment and range rules in validation
  builds (because D3D12 counts buffer view ranges in elements and constant buffers in 256-byte
  blocks):
    - buffer `ReadView` and `ReadWriteView` ranges must have an `offset` that is a multiple of
      **16 bytes** and of the element size (`stride`, or 4 bytes for raw views where
      `stride == 0`), a non-zero `size` that is a multiple of the element size, and
      `[offset, offset + size)` must fit within the buffer;
    - `ConstantBufferView` ranges must have an `offset` that is a multiple of **256 bytes**;
      their `size` is rounded up to a multiple of 256 bytes, and `[offset, offset +
      roundedSize)` must fit within the buffer.
- **Slots are checked** in validation builds: writing to a slot at or past `resourceCount` (or
  `samplerCount` for samplers) is reported as a programmer error (on D3D12, an unchecked write
  would silently write past the heap).

## How the heap works on each backend

=== "RI"

    `createDescriptorHeap` creates both arrays, and `writeDescriptors` writes any number of
    resource descriptors in one call (`writeSamplers` does the same for samplers).

    ```cpp
    --8<-- "snippets/ri/compute.cpp:write-descriptors-span"
    ```

=== "Vulkan"

    Vulkan has no descriptor heap in its core API. RI emulates one using the layout DXC
    generates for `ResourceDescriptorHeap[]` by default ([P94](../design-notes/decisions.md#p94)):

    - **set 0, binding 0** is one large array of **mutable descriptors**
      (`VK_EXT_mutable_descriptor_type`): each slot can hold any supported resource descriptor
      (buffer, image, or acceleration structure);
    - **set 1, binding 0** is the sampler array. DXC's default puts samplers at set 0,
      binding 1; RI's compile rule moves them with `-fvk-bind-sampler-heap 0 1`, so both arrays
      can be sized independently ([Compiling shaders](shaders.md)). A shader compiled without
      this flag is rejected at pipeline creation with a readable error;
    - both arrays use **update-after-bind**, **partially bound**, and **variable descriptor
      count** flags: you can write slots while the set is bound, leave unused slots empty, and
      choose each heap's size at creation time;
    - RI creates one set layout per array for the whole device, so every pipeline is compatible
      with every heap.

    `writeDescriptors` issues a single `vkUpdateDescriptorSets` call for the whole list.

    ```cpp
    --8<-- "snippets/vulkan/compute.cpp:set-layout"
    ```

    ```cpp
    --8<-- "snippets/vulkan/compute.cpp:create-heap"
    ```

    The closest native match to D3D12, `VK_EXT_descriptor_heap`, is not available on every
    target driver yet and was measured to be slower or no faster on current drivers, so RI keeps
    descriptor sets for now and will revisit the extension when drivers and DXC mature.

=== "D3D12"

    Two shader-visible `ID3D12DescriptorHeap` objects: `D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV`
    and `D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER`. A slot's CPU handle is the heap's start handle
    plus `slot` times the descriptor increment size. `writeDescriptors` calls the matching
    `Create*View` method (`CreateShaderResourceView`, `CreateUnorderedAccessView`, or
    `CreateConstantBufferView`) once per write.

    ```cpp
    --8<-- "snippets/d3d12/compute.cpp:create-heap"
    ```

## Related decisions

- [P6](../design-notes/decisions.md#p6): bindless first.
- [P30](../design-notes/decisions.md#p30): the shader decides how it reaches the heap.
  Resources declared at registers (not through the heap) are not supported yet: pipeline
  creation reports a readable error.
- [P42](../design-notes/decisions.md#p42): you write descriptors into slots you choose.
- [P59](../design-notes/decisions.md#p59): heap sizes are yours, within device limits; writes
  take effect at once.
- [P87](../design-notes/decisions.md#p87): descriptor kinds named by access.
- [P94](../design-notes/decisions.md#p94): the Vulkan mechanism (D1), the batching form, the
  view alignment rule, heap before pipeline.
