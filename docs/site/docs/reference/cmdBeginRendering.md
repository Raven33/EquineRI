---
symbols: [RI::cmdBeginRendering, RI::cmdEndRendering, RI::RenderingDesc, RI::RenderingSize, RI::ColorAttachment, RI::DepthAttachment, RI::LoadOp, RI::StoreOp, RI::ClearValue]
---

# RI::cmdBeginRendering, RI::cmdEndRendering

## What it does

`RI::cmdBeginRendering(cmd, desc)` opens a **rendering section**: the draws recorded until
`RI::cmdEndRendering(cmd)` write to the attachments listed in `desc`
([P40](../design-notes/decisions.md#p40)). See [Rendering sections](../concepts/rendering.md)
for the ideas; this page lists the details.

`RenderingDesc` lists:

- `colors`: up to 8 `ColorAttachment`s, in the order the pixel shader's `SV_Target0`,
  `SV_Target1`, ... write them;
- `depth`: an optional `DepthAttachment`.

Each attachment has a `view` (of a texture with `TextureUsage::eRenderTarget` for color or
`TextureUsage::eDepthStencil` for depth), a load operation (`eLoad`, `eClear`, `eDontCare`;
default `eLoad`), a store operation (`eStore`, `eDontCare`; default `eStore`), and a `clear`
value used when the load operation is `eClear`. A depth attachment also has `stencilLoad` and
`stencilStore`, and the read-only flags `depthReadOnly` and `stencilReadOnly`
([P75](../design-notes/decisions.md#p75)); with a format that has no stencil (`eD16Unorm`,
`eD32Float`) the stencil fields are ignored, `eClear` included. Any attachment may name a single-sampled
`resolveTo` view and a `resolveMode` so `cmdEndRendering` [resolves](resolve.md) the
multisampled attachment into it ([P52](../design-notes/decisions.md#p52)). Shaders may sample
the depth texture during a read-only section only if the texture was created with
`TextureUsage::eReadOnlyDepthSampling` ([P97](../design-notes/decisions.md#p97)).

At `cmdBeginRendering`, RI:

1. switches each attachment into its attachment layout when the backend needs it, discarding
   previous contents when the load operation is not `eLoad`;
2. clears the attachments whose load operation is `eClear`;
3. sets the viewport and scissor from `(0, 0)` to the minimum width and height across all
   attachments, with clip-space y pointing up on both backends
   ([`cmdSetViewport`, `cmdSetScissor`](cmdSetViewport.md) change them until the section ends).

At `cmdEndRendering`, RI switches the attachments (and any resolve targets) back to their
[resting layouts](../concepts/layouts.md) ([P68](../design-notes/decisions.md#p68)).

### Sections without attachments

`RI::cmdBeginRendering(cmd, RI::RenderingSize{width, height})` opens a section with no
attachments ([P105](../design-notes/decisions.md#p105)). Rasterization covers `width` ×
`height` pixels, and pixel shaders write only to storage views (`ReadWriteView`s), such as a
shadow atlas written with `InterlockedMin`, voxelization, or a visibility buffer built with
atomics. The viewport and scissor start covering `(0, 0)` to `(width, height)`. Pipelines
used in this section must have empty `colorFormats`, no `depthFormat`, and `samples = 1`.

```cpp
RI::cmdBeginRendering(cmd, RI::RenderingSize{.width = 4096, .height = 4096});
RI::cmdSetPipeline(cmd, shadowPipeline); // no color or depth format
RI::cmdSetViewport(cmd, tile);
RI::cmdDrawMesh(cmd, groups, 1, 1);
RI::cmdEndRendering(cmd);
RI::cmdBarrier(cmd, RI::Stage::ePixel, RI::Stage::ePixel); // storage writes, then reads
```

The pixel shader's storage writes are ordered like any other storage writes, using
[`cmdBarrier`](cmdBarrier.md) with `Stage::ePixel`. Vulkan passes the size as the render area
of a dynamic-rendering section with zero attachments; D3D12 binds no render targets and
bounds rasterization with the viewport and scissor alone.

## Signature

--8<-- "generated/signatures/RI.cmdBeginRendering.md"

--8<-- "generated/signatures/RI.cmdEndRendering.md"

--8<-- "generated/signatures/RI.RenderingDesc.md"

--8<-- "generated/signatures/RI.RenderingSize.md"

--8<-- "generated/signatures/RI.ColorAttachment.md"

--8<-- "generated/signatures/RI.DepthAttachment.md"

--8<-- "generated/signatures/RI.LoadOp.md"

--8<-- "generated/signatures/RI.StoreOp.md"

--8<-- "generated/signatures/RI.ClearValue.md"

## Example

```cpp
--8<-- "snippets/ri/textures.cpp:rendering"
```

A read-only depth section, sampling the depth texture while testing against it:

```cpp
--8<-- "snippets/ri/textures.cpp:read-only-depth"
```

## The same in native code

=== "RI"

    ```cpp
    --8<-- "snippets/ri/textures.cpp:rendering"
    ```

=== "Vulkan"

    ```cpp
    --8<-- "snippets/vulkan/textures.cpp:rendering"
    ```

    ```cpp
    --8<-- "snippets/vulkan/textures.cpp:read-only-depth"
    ```

    What to watch for: each `VkRenderingAttachmentInfo` names the layout the image is in
    during the section, so the transition comes first. A depth-stencil view is given twice,
    as depth and as stencil attachment. The negative viewport height makes clip space y-up
    like D3D12 (Vulkan 1.1 core). With `VK_KHR_unified_image_layouts`, `GENERAL` everywhere
    replaces these transitions.

=== "D3D12"

    ```cpp
    --8<-- "snippets/d3d12/textures.cpp:rendering"
    ```

    ```cpp
    --8<-- "snippets/d3d12/textures.cpp:read-only-depth"
    ```

    What to watch for: render targets are bound by CPU descriptor (`OMSetRenderTargets`), and
    clearing is a command (`ClearRenderTargetView`), not a load operation. There is no "end":
    the next barrier moves the textures on. A read-only section needs a read-only DSV and the
    `DEPTH_STENCIL_READ` layout.

## Rules and errors

- A `RenderingDesc` has at least one attachment, and at most 8 colors (**programmer
  error**, in every build); a section without attachments takes the `RenderingSize` form.
- A `RenderingSize` is 1 to 16384 pixels wide and high (**programmer error** in validation
  builds).
- Color attachments need `TextureUsage::eRenderTarget` usage, and the depth attachment
  needs `TextureUsage::eDepthStencil`. On D3D12, RI reports a **programmer error** otherwise;
  on Vulkan, the Vulkan validation layer reports it.
- Attachment views should cover one mip; a view with several layers renders to all of them
  (layered rendering).
- Only one rendering section may be open at a time on a command list, and `cmdEndRendering`
  requires an open section (**programmer error** in validation builds on Vulkan, and in
  every build on D3D12).
- An attachment or a `resolveTo` target placed over memory another resource used must be
  [discarded](cmdDiscard.md) first (validation builds report this at `cmdBeginRendering`).
- In a read-only depth section, also set `stencilReadOnly` for formats with stencil, keep
  `load` (and `stencilLoad`) at `eLoad` so the attachment is not cleared, and use pipelines
  that do not write depth (validation builds report a depth-writing pipeline as a
  **programmer error** at `cmdSetPipeline`).
- Each pipeline used in the section must match the attachments' formats and sample count
  ([`createGraphicsPipeline`](graphicsPipeline.md)).
- `StoreOp::eDontCare` is a hint: on D3D12 it has no effect today.
- For MSAA resolve at the end of a section (`resolveTo` and `resolveMode`), see
  [`cmdResolve`](resolve.md) for supported formats, modes, and validation rules.

## Related decisions

- [P40](../design-notes/decisions.md#p40): rendering sections, per-attachment load and store.
- [P75](../design-notes/decisions.md#p75): read-only depth.
- [P68](../design-notes/decisions.md#p68): RI's switches around the section.
- [P16](../design-notes/decisions.md#p16): no layouts in the API.
- [P52](../design-notes/decisions.md#p52): MSAA resolve.
- [P105](../design-notes/decisions.md#p105): sections without attachments.
