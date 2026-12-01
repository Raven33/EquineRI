---
symbols: [RI::copyLayout, RI::CopyLayout, RI::cmdCopyBufferToTexture, RI::cmdCopyTextureToBuffer, RI::cmdCopyTexture, RI::copyBytesPerTexel, RI::Offset]
---

# RI::copyLayout, RI::cmdCopyBufferToTexture, RI::cmdCopyTextureToBuffer, RI::cmdCopyTexture

## What it does

These functions copy texels between buffers and texture views, or between two texture views
([P47](../design-notes/decisions.md#p47)):

- `RI::copyLayout(device, view, region)` returns a `RI::CopyLayout` describing how the texels of
  `view` (within `region`) are laid out in a buffer: `rowPitch` is the byte stride from one row to
  the next, `layerPitch` is the byte stride from one layer to the next, `size` is the total number
  of bytes the copy reads or writes from the buffer offset, and `alignment` is the required
  alignment of that buffer offset. Because these pitches and alignments depend on the backend and
  GPU, always query them with `copyLayout` instead of computing them yourself.
- `RI::cmdCopyBufferToTexture(cmd, src, srcOffset, dst, region)` copies texels from buffer `src`
  (starting at byte offset `srcOffset`) into texture view `dst` (for example, an upload from
  `MemoryKind::eUpload` memory).
- `RI::cmdCopyTextureToBuffer(cmd, src, dst, dstOffset, region)` copies texels from texture view
  `src` into buffer `dst` (starting at byte offset `dstOffset`; for example, a readback into
  `MemoryKind::eReadback` memory).
- `RI::cmdCopyTexture(cmd, src, dst, region, dstOffset)` copies `region` from texture view `src`
  to `dstOffset` in texture view `dst`.

Every copy covers **one mip and every layer of the view**, so create a [view](view.md) of the mip
and layers you want to copy. Within each layer, `region` (an `RI::Rect` with `x`, `y`, `width`,
and `height`) selects the texels to copy ([P108](../design-notes/decisions.md#p108)); if left at
its default (`{}`, where `x`, `y`, `width`, and `height` are all 0), it selects the whole mip.
Pass the same `region` to `RI::copyLayout` to get the buffer layout for that region; the returned
`CopyLayout` sets `width` and `height` to the region's dimensions. For example, reading the single
pixel under the mouse uses a 1x1 region rather than copying the whole frame. For depth-stencil
formats, copy one aspect at a time using a view with `Aspect::eDepth` or `Aspect::eStencil`.
`RI::copyBytesPerTexel(format, aspect)` returns the texel size in bytes: 2 bytes for
`Format::eD16Unorm`, 4 bytes for other depth formats (including 24-bit depth, which is padded to 4
bytes), 1 byte for stencil, and the format's texel size for color formats.

For a [3D texture](texture.md#shapes), the view's `layerCount` selects **depth slices** instead of
array layers: `layout.layers` equals the number of slices in the view, and those slices follow
each other in the buffer with no padding (`layout.layerPitch` equals `layout.rowPitch *
layout.height`, as D3D12 requires). You can also copy between a 3D view and a 2D-array view that
has the same number of layers using `RI::cmdCopyTexture`.

For buffer-to-buffer copies, use [`RI::cmdCopyBuffer`](cmdCopyBuffer.md).

## Signature

--8<-- "generated/signatures/RI.copyLayout.md"

--8<-- "generated/signatures/RI.CopyLayout.md"

--8<-- "generated/signatures/RI.cmdCopyBufferToTexture.md"

--8<-- "generated/signatures/RI.cmdCopyTextureToBuffer.md"

--8<-- "generated/signatures/RI.cmdCopyTexture.md"

--8<-- "generated/signatures/RI.copyBytesPerTexel.md"

## Example

```cpp
--8<-- "snippets/ri/copies.cpp:upload"
```

```cpp
--8<-- "snippets/ri/copies.cpp:readback"
```

## The same in native code

=== "RI"

    ```cpp
    --8<-- "snippets/ri/copies.cpp:upload"
    ```

=== "Vulkan"

    ```cpp
    --8<-- "snippets/vulkan/copies.cpp:upload"
    ```

    What to watch for: the image must be in `TRANSFER_DST_OPTIMAL` (or `GENERAL`) during the
    copy, so a sampled texture needs a transition there and back. `bufferRowLength` is in
    texels, not bytes.

=== "D3D12"

    ```cpp
    --8<-- "snippets/d3d12/copies.cpp:upload"
    ```

    What to watch for: rows are 256-byte aligned and each subresource's data starts on a
    512-byte boundary; `GetCopyableFootprints` gives the exact layout. Record one
    `CopyTextureRegion` call per subresource (per layer and per plane).

## How RI does it

- **Vulkan**: Uses `vkCmdCopyBufferToImage2`, `vkCmdCopyImageToBuffer2`, and `vkCmdCopyImage2`
  with one region, mapping the copy `region` to the image offset and extent. `copyLayout` aligns
  `rowPitch` to `optimalBufferCopyRowPitchAlignment` (and a whole multiple of the texel size), and
  `alignment` to at least `optimalBufferCopyOffsetAlignment`, the texel size, and 4. A texture
  that rests in `VK_IMAGE_LAYOUT_GENERAL` is copied in place; textures in
  `LayoutMode::eTransitions` (mode T) switch to the transfer layout
  (`VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL` or `VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL`) before the copy
  and back afterward, using RI's exact/full barrier halves ([P68](../design-notes/decisions.md#p68)).
- **D3D12**: Uses `CopyTextureRegion` once per layer (or once for all slices of a 3D view in buffer
  copies, and once per slice in `cmdCopyTexture`). `copyLayout` aligns `rowPitch` to 256 bytes and
  `alignment` (and non-3D `layerPitch`) to 512 bytes. The buffer footprint takes the region's
  `width` and `height`; `region.x` and `region.y` set the destination offset in
  `cmdCopyBufferToTexture` and the source `D3D12_BOX` in `cmdCopyTextureToBuffer` and
  `cmdCopyTexture` (with `dstOffset` as the destination offset). Textures with copy usage rest in
  `DIRECT_QUEUE_COMMON`, which allows copies directly without a layout switch.

## Rules and errors

- A texture written by a copy needs `TextureUsage::eCopyDst`, and a texture read by a copy needs
  `TextureUsage::eCopySrc` (**programmer error** in validation builds). A buffer read by a copy
  needs `BufferUsage::eCopySrc`, and a buffer written by a copy needs `BufferUsage::eCopyDst`
  (**programmer error**).
- The texture view must cover one mip and one aspect (not both depth and stencil). Buffer copies
  require a single-sampled texture.
- The buffer offset must be a multiple of `layout.alignment`, and `offset + layout.size` must fit
  within the buffer.
- `region` must not be empty and must lie inside the mip; if left default (`width` and `height` 0),
  `x` and `y` must also be 0. Depth, stencil, and multisampled views can only be copied whole, as
  D3D12 requires (**programmer error** for a smaller region on both backends).
- In `cmdCopyTexture`, `region` placed at `dstOffset` must fit inside the destination mip, and the
  source and destination views must have the same layer count, sample count, and texel byte size.
- Copies cannot be recorded inside a rendering section. They count as `Stage::eCopy` for
  [barriers](cmdBarrier.md): place a barrier after the work that wrote the source, and another
  before the work that reads the destination.
- A texture placed over memory that another resource used must be [discarded](cmdDiscard.md)
  before a copy writes to it (validation builds report this).

## Related decisions

- [P47](../design-notes/decisions.md#p47): copy commands and the copy-layout query.
- [P68](../design-notes/decisions.md#p68): RI's layout switches around its own operations.
- [P108](../design-notes/decisions.md#p108): copy regions.
