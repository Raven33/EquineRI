---
symbols: [RI::D3D12::native, RI::D3D12::NativeDescriptorHeap, RI::D3D12::NativePipeline, RI::D3D12::NativeTexture]
---

# D3D12: native objects behind RI objects

## What it does

The core RI objects have `RI::D3D12::native(...)` overloads in `<RI/D3D12/Native.hpp>` that
return the D3D12 object(s) behind them ([P84](../../design-notes/decisions.md#p84)). Use them for
operations RI does not wrap, such as setting debug names for PIX, querying device features, or
recording native commands.

| RI object | `RI::D3D12::native(...)` returns |
|---|---|
| `Device` | `NativeDevice`: factory, adapter, device, `DIRECT` queue, and feature level (see [device creation](device-creation.md)) |
| `Memory` | `ID3D12Heap *` |
| `Buffer` | `ID3D12Resource *` |
| `DescriptorHeap` | `NativeDescriptorHeap`: the shader-visible `CBV_SRV_UAV` and `SAMPLER` heaps |
| `Pipeline` | `NativePipeline`: the `ID3D12PipelineState` and the root signature RI built |
| `CommandList` | `ID3D12GraphicsCommandList7 *` |
| `Texture` | `NativeTexture`: the `ID3D12Resource *` and the layout it rests in |
| `QueryPool` | `ID3D12QueryHeap *` (whose heap type matches `QueryPoolDesc::type`) |

A `TextureView` has no native object on D3D12 because D3D12 has no view objects, only descriptors.
RI stores each view's render-target and depth-stencil descriptors in its own CPU-only heaps.

All returned pointers are **borrowed**: RI keeps its references and releases them when you destroy
the RI object. Call `AddRef` if you need a pointer to outlive the RI object.

## Signature

--8<-- "generated/signatures/RI.D3D12.native.md"

--8<-- "generated/signatures/RI.D3D12.NativeDescriptorHeap.md"

--8<-- "generated/signatures/RI.D3D12.NativePipeline.md"

--8<-- "generated/signatures/RI.D3D12.NativeTexture.md"

## Example: name a buffer

```cpp
--8<-- "snippets/d3d12/native-device.cpp:object-handles"
```

## Example: a native command in an RI command list

```cpp
--8<-- "snippets/d3d12/native-device.cpp:native-command"
```

## Example: a texture and its resting layout

`NativeTexture::restingLayout` is the layout the texture rests in between RI operations
([Image layouts are RI's business](../../concepts/layouts.md)): `DIRECT_QUEUE_COMMON` for
textures that shaders or copies use, or `RENDER_TARGET` / `DEPTH_STENCIL_WRITE` for
attachment-only textures. If native code transitions a texture to another layout, it must return
the texture to `restingLayout` before RI uses it again.

```cpp
--8<-- "snippets/d3d12/native-device.cpp:native-texture"
```

## Example: a query heap

```cpp
--8<-- "snippets/d3d12/native-device.cpp:native-query-pool"
```

## The same in native code

=== "RI"

    ```cpp
    --8<-- "snippets/d3d12/native-device.cpp:object-handles"
    ```

=== "Vulkan"

    The Vulkan equivalents: [Vulkan: native handles](../vulkan/objects.md).

=== "D3D12"

    In a plain D3D12 program you already hold these objects; see
    [`createBuffer`](../../reference/buffer.md) and the other reference pages for how each is
    created.

## Rules

- Do not call `Release` on a borrowed pointer unless you called `AddRef` on it first.
- If you record native commands directly on `RI::D3D12::native(cmd)` between RI commands, leave
  the state RI relies on unchanged: the descriptor heaps, root signature, pipeline state, root
  constants, primitive topology, and (inside a rendering section) the viewport, scissor, and
  stencil reference. Commands that bind no state (such as copies, `WriteBufferImmediate`, queries, and
  debug markers) are safe on their own. If your native commands change state or texture layouts,
  wrap them in a [native section](../sections.md) (`beginNative` / `endNative`) so RI saves and
  restores its state ([P27](../../design-notes/decisions.md#p27),
  [P70](../../design-notes/decisions.md#p70)).
- **A texture must be in its resting layout whenever RI uses it**: transition every texture you
  moved back to `restingLayout` with an enhanced texture barrier—either directly or through
  `endNative`—before the next RI command that may touch it and before the command list ends
  ([P27](../../design-notes/decisions.md#p27)).
- RI's buffers are placed resources that stay in the `UNDEFINED` layout (enhanced barriers), so
  they never need layout transitions; synchronize native buffer work with RI's
  [`cmdBarrier`](../../reference/cmdBarrier.md) or your own global barriers.
- RI's root signatures enable `CBV_SRV_UAV_HEAP_DIRECTLY_INDEXED` and
  `SAMPLER_HEAP_DIRECTLY_INDEXED`, and place root constants at parameter 0 (`b0, space999`) when
  the shader declares root data.

## Related decisions

- [P84](../../design-notes/decisions.md#p84): native access is gated.
- [P22](../../design-notes/decisions.md#p22): native resources are always reachable.
- [P27](../../design-notes/decisions.md#p27), [P70](../../design-notes/decisions.md#p70):
  [native sections](../sections.md).
- [P67](../../design-notes/decisions.md#p67): RI builds the root signature from the DXIL.
