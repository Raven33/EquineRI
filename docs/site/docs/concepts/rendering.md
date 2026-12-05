# Rendering sections

## What a rendering section is

Draws take place inside a **rendering section**, a stretch of the command list opened by
[`cmdBeginRendering`](../reference/cmdBeginRendering.md) and closed by `cmdEndRendering`
([P40](../design-notes/decisions.md#p40)). Most sections bind **attachments**—up to 8 color
textures and one depth (and stencil) texture—though you can also open a section without
attachments by passing a `RenderingSize` when pixel shaders write only to storage views. There
are no render pass or framebuffer objects: you describe the section inline where you record it.

```cpp
--8<-- "snippets/ri/textures.cpp:rendering"
```

Each attachment is a [texture view](textures.md#views) of a texture created with
`TextureUsage::eRenderTarget` (color) or `TextureUsage::eDepthStencil` (depth).

## Load and store operations

Each attachment specifies what happens to its contents at the start and at the end of the section.

| At the start (`LoadOp`) | Meaning |
|---|---|
| `eLoad` (default) | keep what the texture holds |
| `eClear` | set every texel to the attachment's `clear` value |
| `eDontCare` | the contents are not needed, because the draws will cover every texel |

| At the end (`StoreOp`) | Meaning |
|---|---|
| `eStore` (default) | keep what the section wrote |
| `eDontCare` | the results are not needed after the section (for example, a depth buffer used only for this pass) |

Use `eClear` or `eDontCare` whenever you do not need the previous contents, so the GPU can skip
reading them. A depth-stencil attachment has separate operations for its stencil aspect:
`stencilLoad` and `stencilStore`.

**Clear values.** `ClearValue::color` holds four floats for color attachments; for unsigned
integer formats, pass whole numbers (for example, `2.0f` clears to `2`). `ClearValue::depth`
(default `1.0f`) and `ClearValue::stencil` (default `0`) set the clear values for the depth
attachment.

Load operations do not replace a [discard](textures.md#discard-and-aliasing): a texture that
takes over another resource's memory must be discarded with `cmdDiscard` first, even if its
section clears it.

## Viewport and scissor

At the start of every section, RI sets the viewport and the scissor to cover the attachments:
from `(0, 0)` to the size of the **smallest** attachment (or the given `RenderingSize`), with
depth from `0` to `1`. A view of mip 1 of a 1024×1024 texture is 512×512, so the section's
default viewport and scissor are 512×512. Inside the section, you can change them with
[`cmdSetViewport` and `cmdSetScissor`](../reference/cmdSetViewport.md) (for example, for
split-screen, shadow-atlas tiles, or clipped UI); they are reset to cover the attachments again
when the next section begins ([P103](../design-notes/decisions.md#p103)).

## Clip space points up on both backends

The same vertex shader produces the same image on both backends. In clip space, x goes right,
**y goes up**, and depth goes from 0 (near) to 1 (far), as in D3D12; the top-left texel of a
texture is at clip-space `(-1, 1)`.

Vulkan's clip space has y pointing down. RI flips it with a **negative viewport height** (a
standard Vulkan 1.1 feature): the viewport starts at the bottom of the target and has height
`-height`. The projected winding of triangles is flipped with it, so `frontCounterClockwise`
means the same thing on both backends: a triangle is counter-clockwise when its vertices turn
counter-clockwise on screen, that is in clip space with y up. A port of a Vulkan program that
negates y to undo Vulkan's y-down clip space also mirrors its triangles, so it needs the
opposite of the original's front-face setting. Test `texture.front_face_winding` checks the
rule.

## Read-only depth

Some effects, such as soft particles or decals, test against the depth buffer while sampling it
in the pixel shader. Normally a texture cannot be an attachment and a shader input at once. Set
`depthReadOnly` (and `stencilReadOnly`, for a format with stencil) on the depth attachment,
and the section uses a read-only depth layout that allows both
([P75](../design-notes/decisions.md#p75)). A texture sampled this way must be created with
`TextureUsage::eReadOnlyDepthSampling` ([P97](../design-notes/decisions.md#p97)):

```cpp
--8<-- "snippets/ri/textures.cpp:read-only-depth"
```

In a read-only depth section:

- pipelines must not write depth (`DepthState::write` must be `false`, whatever `test` is).
  In validation builds, setting a depth-writing pipeline is a **programmer error**:
  `cmdSetPipeline: the pipeline writes depth, but the rendering section's depth is read-only
  (P75)`;
- keep the load operation at `eLoad` (the default): a read-only attachment is not cleared;
- nothing is stored for the read-only aspects, whatever the store operation says;
- shaders may sample the depth texture only if it has `TextureUsage::eReadOnlyDepthSampling`.
  Without that flag, a read-only section is still allowed for depth testing alone, but shaders
  must not sample the texture inside it: on Vulkan without unified layouts, a sampled depth
  texture rests in the layout fastest for ordinary sampling, which is not the read-only depth
  layout, and RI switches it around the section. RI cannot see bindless reads, so this rule is
  not checked.

## Around the section: RI's layout switches

`cmdBeginRendering` switches each attachment into its attachment layout when the backend needs
it, and `cmdEndRendering` switches it back to its resting layout
([P68](../design-notes/decisions.md#p68)). You do not write any layout transitions yourself; see
[Image layouts are RI's business](layouts.md). What you do write is the barrier between the
section and the commands that read its results:

```cpp
--8<-- "snippets/ri/textures.cpp:barrier-render-sample"
```

## Inside a section

Inside a rendering section, you can bind graphics pipelines and state (`cmdSetPipeline` with a
graphics pipeline whose attachment formats and sample count match the section, `cmdSetHeap`,
`cmdSetRootData`, `cmdSetViewport`, `cmdSetScissor`, `cmdSetStencilReference`,
`cmdSetIndexBuffer`), record draws (`cmdDraw`, `cmdDrawIndexed`, `cmdDrawMesh`, and graphics
`cmdExecuteIndirect` calls), and record timestamps, queries, or debug markers.

Operations that modify resources outside rasterization or change the section are not allowed:
clears, copies, discards, `cmdResolve`, query resets and resolves, and another
`cmdBeginRendering`. In validation builds these are reported as programmer errors—for example,
`cmdClearTexture: not allowed inside a rendering section (cmdEndRendering first)`. Barriers
belong outside sections too: end the section, record the barrier, and begin the next one.

## In native code

=== "RI"

    ```cpp
    --8<-- "snippets/ri/textures.cpp:rendering"
    ```

=== "Vulkan"

    Vulkan uses dynamic rendering (`vkCmdBeginRendering`, Vulkan 1.3), with the layout
    transitions written by hand:

    ```cpp
    --8<-- "snippets/vulkan/textures.cpp:rendering"
    ```

=== "D3D12"

    D3D12 has no section object: render targets are bound, cleared with commands, and drawn
    to; the transitions are texture barriers:

    ```cpp
    --8<-- "snippets/d3d12/textures.cpp:rendering"
    ```

## Related decisions

- [P40](../design-notes/decisions.md#p40): rendering sections with per-attachment load and
  store operations.
- [P75](../design-notes/decisions.md#p75): read-only depth.
- [P68](../design-notes/decisions.md#p68): RI's switches around a section.
- [P38](../design-notes/decisions.md#p38): pipelines know their attachment formats.
- [P52](../design-notes/decisions.md#p52): MSAA resolve.
