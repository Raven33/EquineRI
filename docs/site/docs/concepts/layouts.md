# Image layouts are RI's business

## What you never see

On both Vulkan and D3D12, a texture is not just raw memory. The GPU keeps each texture in a **layout**, an internal arrangement suited to one kind of use (such as a render target, depth test, shader read, or copy). Before a texture can be used in a different way, the program must *transition* it by naming the texture, its old layout, and its new layout. In a renderer written directly against Vulkan or D3D12, this tracking is a large share of the code and a common source of bugs.

In RI you never name, track, or transition a layout
([P16](../design-notes/decisions.md#p16)). No portable RI function takes a layout, no portable RI struct has one, and your code is the same on every backend and every GPU. Instead, you specify:

- **usage flags** at texture creation ([`TextureUsage`](../reference/texture.md)), which declare
  what the texture is used for;
- **rendering sections**, clears, copies, and discards, which are RI's own operations;
- **barriers** between your own commands, which name pipeline stages rather than textures
  ([`cmdBarrier`](../reference/cmdBarrier.md)).

The rest of this page explains how each backend implements this model. You do not need these details to use RI, but they explain the rules you do see (why `cmdDiscard` exists, why barriers name no texture, and what each usage flag costs).

## The idea: every texture rests in one layout

RI's layout model is called **A'** in the design notes. Each texture is assigned one **resting layout** when it is created, chosen from its usage flags and format ([P58](../design-notes/decisions.md#p58)). Between operations, every texture is in its resting layout:

- Your **shaders** (compute, vertex, pixel) read and write textures in their resting layout. Because RI cannot see which textures a bindless shader accesses, the resting layout must already allow shader access.
- RI's **own operations** (rendering sections, clears, and copies) know exactly which textures they touch. When an operation needs a different layout, RI switches the texture into that layout at the start of the operation and switches it back to its resting layout at the end.

Because every operation begins and ends with textures at rest, a texture is never left in an unexpected layout, there is no per-texture state to track across command lists, and every command list starts and ends with all textures in their resting layouts.

## D3D12: resting layouts per usage

D3D12 (with enhanced barriers) provides `DIRECT_QUEUE_COMMON`, a layout that allows shader reads, shader writes, and copies on the direct queue without transitions. RI uses it whenever a texture can be accessed by shaders or copies:

| Texture usage | Resting layout |
|---|---|
| any of `eSampled`, `eStorage`, `eCopySrc`, `eCopyDst` | `DIRECT_QUEUE_COMMON` |
| `eRenderTarget` only | `RENDER_TARGET` |
| `eDepthStencil` only | `DEPTH_STENCIL_WRITE` |

For example, a render target that shaders also sample rests in `DIRECT_QUEUE_COMMON`: `cmdBeginRendering` switches it to `RENDER_TARGET`, and `cmdEndRendering` switches it back. A render target that is only ever rendered to rests in `RENDER_TARGET` and needs no switch at all.

## Vulkan: three modes

Vulkan has more layouts, and drivers differ in how fast each layout is. The Vulkan backend selects one of three **layout modes** when the device is created ([P78](../design-notes/decisions.md#p78)). The mode is internal to the backend and requires no changes to your code.

| Mode | Used when | Resting layout | Switches |
|---|---|---|---|
| `eUnified` | the driver supports `VK_KHR_unified_image_layouts` and its `unifiedImageLayouts` feature is enabled | `GENERAL` for every texture | none: the extension makes `GENERAL` as fast as specialized layouts |
| `eTransitions` (mode T) | the driver lacks `VK_KHR_unified_image_layouts` (or its feature is off) | per usage, like D3D12 | around RI's operations |
| `eGeneral` (mode G) | forced for testing or measuring | `GENERAL` for every texture | none, though attachments may lose compression on some GPUs |

In `eTransitions` (mode T), the resting layouts are:

| Texture usage | Resting layout |
|---|---|
| `eStorage` (with any other flags) | `GENERAL` |
| `eSampled` (color) | `READ_ONLY_OPTIMAL` |
| `eSampled` (depth) | `SHADER_READ_ONLY_OPTIMAL` (fastest for sampling; read-only depth sections switch it) |
| `eSampled` + `eReadOnlyDepthSampling` (depth) | `READ_ONLY_OPTIMAL` (no switch in read-only depth sections, [P97](../design-notes/decisions.md#p97)) |
| `eRenderTarget` (without `eStorage` or `eSampled`) | `COLOR_ATTACHMENT_OPTIMAL` |
| `eDepthStencil` (without `eStorage` or `eSampled`) | `ATTACHMENT_OPTIMAL` |
| copies only | `GENERAL` |

You can read the active mode from `RI::Vk::native(device).layoutMode`, and force a specific mode at device creation ([Vulkan: device creation](../native/vulkan/device-creation.md)).

## RI's switches: an exact half and a full half

A layout switch is a barrier, and a barrier has two halves: what earlier work it waits for, and what later work it blocks. Because RI knows its own operation, the half touching that operation is **exact**, while the half touching your surrounding work is **full** ([P68](../design-notes/decisions.md#p68)):

- A switch **into** an RI operation (at `cmdBeginRendering`, or before a clear or copy) waits for all earlier work and blocks only that operation.
- A switch **back to rest** after an RI operation (at `cmdEndRendering`, or after a clear or copy) waits only for that operation and blocks all later work.

RI emits these switches immediately when the operation is recorded. It never defers or merges your barriers, so there is no hidden barrier state.

When a rendering section switches into an attachment layout and the load operation is `eClear` or `eDontCare` (so the old contents are not needed), the switch starts from `UNDEFINED` and the GPU skips preserving them. On D3D12, `cmdClearTexture` on a render-target or depth-stencil texture also starts its switch from `UNDEFINED`.

## Your barriers are global

Because textures are always in their resting layouts between operations, a barrier between your own commands never needs to change a layout. It only needs to order work and make writes visible, which is what a **global** barrier does: it names pipeline stages, not individual resources ([P36](../design-notes/decisions.md#p36), [P72](../design-notes/decisions.md#p72)). See [Barriers](barriers.md).

Global barriers cover everything that textures **at rest** allow: shader reads and writes, copies, and clears. Attachment writes are a special case because they happen inside a rendering section, and on D3D12 a global barrier cannot name render-target or depth-stencil accesses. On D3D12 and in Vulkan mode T, RI's switch back to rest at `cmdEndRendering` is what makes attachment writes visible to later shaders or copies; a texture that rests in its attachment layout can only be used by later attachment or clear work, which the GPU orders itself.

Write the barrier between rendering and sampling anyway, every time:

```cpp
--8<-- "snippets/ri/textures.cpp:barrier-render-sample"
```

On Vulkan in `eUnified` and `eGeneral` modes, there is no layout switch at `cmdEndRendering`, so this global barrier is what orders the shader sampling after rendering. On D3D12 it adds no extra cost.

## What a texture taking over memory needs

A texture placed over memory previously used by another resource contains garbage, including garbage in its hidden **compression metadata**, which a rendering load operation does not reset. Because RI cannot know when aliased memory changes hands, you must call [`cmdDiscard`](../reference/cmdDiscard.md) before using the new texture ([P69](../design-notes/decisions.md#p69)). `cmdDiscard` transitions the texture from `UNDEFINED` to its resting layout, which resets the metadata. See [Textures and views](textures.md#discard-and-aliasing).

## Is this fast enough?

Hiding layouts has a potential cost: on D3D12 and in Vulkan mode T, an attachment that shaders also read makes a round trip through its resting layout on every rendering section, which can trigger decompression work. Model A' was benchmarked against hand-written optimal transitions under a pass/fail rule fixed before measuring ([P79](../design-notes/decisions.md#p79)): at most 2% slower per realistic frame and 10% per pass (unless the difference is under 0.05 ms) on every tested GPU.

It passes on every tested GPU ([P97](../design-notes/decisions.md#p97)): an NVIDIA RTX 3080 (D3D12, Vulkan `eUnified`), an AMD RDNA2 iGPU (D3D12, Vulkan mode T), and an AMD RDNA2 680M (Vulkan mode T), at both 1080p and 4K, with the realistic frame within +1.5% of hand-written transitions. One pass initially failed (AMD Vulkan reading a depth texture); that led to sampled depth textures resting in the fastest layout for sampling, with `eReadOnlyDepthSampling` reserved for textures sampled during a read-only depth section. Because mode G is never faster on AMD, mode T is chosen automatically when `VK_KHR_unified_image_layouts` is unavailable.

## In native code

=== "RI"

    ```cpp
    --8<-- "snippets/ri/textures.cpp:rendering"
    ```

=== "Vulkan"

    Every transition is yours, written with `vkCmdPipelineBarrier2`:

    ```cpp
    --8<-- "snippets/vulkan/textures.cpp:transition-function"
    ```

    ```cpp
    --8<-- "snippets/vulkan/textures.cpp:rendering"
    ```

    What to watch for: a descriptor names the layout the image will be in when the shader
    reads it, so the layout at draw time must match the descriptor. Separate depth and stencil
    layouts need `separateDepthStencilLayouts`.

=== "D3D12"

    Every layout change is a texture barrier (enhanced barriers):

    ```cpp
    --8<-- "snippets/d3d12/textures.cpp:texture-barrier-function"
    ```

    ```cpp
    --8<-- "snippets/d3d12/textures.cpp:rendering"
    ```

    What to watch for: the sync and access values must be allowed by the layouts on each
    side, and global barriers cannot change layouts.

Native code that operates on RI's textures reads each texture's resting layout from `RI::Vk::native(texture).restingLayout` or `RI::D3D12::native(texture).restingLayout`, and must return the texture to that layout before RI uses it again ([P27](../design-notes/decisions.md#p27)). See [Vulkan: native handles](../native/vulkan/objects.md) and [D3D12: native objects](../native/d3d12/objects.md).

## Related decisions

- [P16](../design-notes/decisions.md#p16): users never see layouts.
- [P58](../design-notes/decisions.md#p58): usage flags decide the resting layout.
- [P68](../design-notes/decisions.md#p68): exact and full halves of RI's switches.
- [P69](../design-notes/decisions.md#p69): discard.
- [P36](../design-notes/decisions.md#p36), [P72](../design-notes/decisions.md#p72): global,
  stage-to-stage barriers.
- [P78](../design-notes/decisions.md#p78): the Vulkan modes.
- [P79](../design-notes/decisions.md#p79): the decision rule of the measurement.
- [P27](../design-notes/decisions.md#p27): native code and resting layouts.
