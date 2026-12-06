---
symbols: [RI::cmdClearTexture, RI::cmdClearBuffer]
---

# RI::cmdClearTexture, RI::cmdClearBuffer

## What it does

Record texture and buffer clears outside [rendering sections](cmdBeginRendering.md) ([P65](../design-notes/decisions.md#p65)):

- `RI::cmdClearTexture(cmd, view, value)` sets every texel of `view` to `value`: it uses
  `value.color` for color textures (pass whole numbers for integer formats) and `value.depth`
  and `value.stencil` for depth-stencil textures. `value.color` is `float`, which holds whole
  numbers exactly only up to 2^24: an integer texture cannot be cleared to `0xFFFFFFFF` this
  way. Write such values with a compute shader instead.
- `RI::cmdClearBuffer(cmd, buffer, value, offset, size)` sets every 32-bit word in a buffer
  range to `value`, interpreted as a raw bit pattern (for example, `0x3f800000` is `1.0f`).
  Omitting `offset` and `size` clears the whole buffer, and `size = kWholeSize` clears from
  `offset` to the end ([P107](../design-notes/decisions.md#p107)).

To clear an attachment at the start of a rendering section, use its load operation
(`LoadOp::eClear`) instead: it is free or nearly so.

For barriers, **clears count as copies**: follow a clear with
[`cmdBarrier(cmd, Stage::eCopy, ...)`](cmdBarrier.md) before reading what it wrote, and precede it with
`cmdBarrier(cmd, ..., Stage::eCopy)` if earlier work used the resource.

## Signature

--8<-- "generated/signatures/RI.cmdClearTexture.md"

--8<-- "generated/signatures/RI.cmdClearBuffer.md"

## Example

```cpp
--8<-- "snippets/ri/textures.cpp:clears"
```

## The same in native code

=== "RI"

    ```cpp
    --8<-- "snippets/ri/textures.cpp:clears"
    ```

=== "Vulkan"

    ```cpp
    --8<-- "snippets/vulkan/textures.cpp:clears"
    ```

    What to watch for: `vkCmdClearColorImage` and `vkCmdClearDepthStencilImage` are transfer
    commands: the image needs `TRANSFER_DST` usage and the `TRANSFER_DST_OPTIMAL` or `GENERAL`
    layout. `vkCmdFillBuffer` needs `TRANSFER_DST` too, and an offset and size that are multiples of 4.

=== "D3D12"

    ```cpp
    --8<-- "snippets/d3d12/textures.cpp:clears"
    ```

    What to watch for: render targets and depth textures are cleared with
    `ClearRenderTargetView` or `ClearDepthStencilView` in their attachment layout. Other
    textures and buffers are cleared with `ClearUnorderedAccessViewFloat` or
    `ClearUnorderedAccessViewUint`, which require an unordered-access view in **both** a
    shader-visible heap and a CPU-only heap, and the resource must allow unordered access.

## How RI does it

- **Vulkan**: RI calls `vkCmdClearColorImage` or `vkCmdClearDepthStencilImage` in place for
  textures resting in `GENERAL`; otherwise it switches the texture to `TRANSFER_DST_OPTIMAL` and
  back ([P68](../design-notes/decisions.md#p68)). For buffers, it calls `vkCmdFillBuffer` with
  the requested range.
- **D3D12**: render targets and depth textures are cleared inside a switch to their attachment
  layout. Storage textures and buffers use an unordered-access clear with descriptors in **RI's
  own small heap**: RI sets that heap for the clear, then sets your heaps (and root signatures)
  again, so your next commands see your heap and no slot of yours is used. Buffers are cleared
  through typed `R32_UINT` views, which may start at any multiple of 4 (whereas a raw view
  requires 16-byte alignment); a range larger than one view (512 MiB, `kMaxBufferViewElements`
  words) is cleared in pieces.

## Rules and errors

- `cmdClearTexture` requires `TextureUsage::eRenderTarget`, `eDepthStencil`, or `eStorage`. On
  D3D12, clearing a texture without one of these usages is a **programmer error**; on Vulkan,
  the validation layer reports it.
- `cmdClearBuffer` requires `BufferUsage::eCopyDst` (**programmer error**). On D3D12, the
  buffer must also be in `MemoryKind::eGPU` or `eGPUUpload` memory because `eUpload` and
  `eReadback` heaps forbid unordered access; violating this is a **programmer error**.
- `cmdClearBuffer` requires `offset` and `size` to be multiples of 4, with a non-empty range
  that fits in the buffer (checked in validation builds, **programmer error**).
- Neither command may be called inside a rendering section (**programmer error**, checked in
  validation builds on Vulkan and in all builds on D3D12).
- A texture placed over memory that another resource previously used must be
  [discarded](cmdDiscard.md) before it is cleared (reported as a **programmer error** in
  validation builds).
- On D3D12, a storage-texture or buffer clear switches descriptor heaps twice, which may cost
  a short stall on some GPUs.

## Related decisions

- [P65](../design-notes/decisions.md#p65): clears are RI commands; D3D12 uses RI's own heap and
  restores the user's.
- [P68](../design-notes/decisions.md#p68): RI's layout switches around its own operations.
- [P40](../design-notes/decisions.md#p40): clears at the start of a section are load
  operations.
- [P107](../design-notes/decisions.md#p107): buffer clears take a range.
