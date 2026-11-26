---
symbols: [RI::cmdDiscard]
---

# RI::cmdDiscard

## What it does

`RI::cmdDiscard(cmd, view)` declares that the texture contents in `view` are no longer
needed and resets that range: existing texels become undefined, and any hidden compression
metadata is reinitialized ([P69](../design-notes/decisions.md#p69)).

It is **required** before the first use of a texture whose memory previously held another
resource (aliasing: see [Textures and views](../concepts/textures.md#discard-and-aliasing)).
Stale compression metadata can corrupt rendering, and a load operation (`eClear`,
`eDontCare`) does not reset it or count as a discard. You may also call `cmdDiscard` on a
texture whose contents you no longer need before rendering to it with `eDontCare`.

A discard is a **full barrier** for the view: it waits for all earlier work and blocks all
later work. Record `cmdDiscard` once, right before the texture's first use, outside any
rendering section.

## Signature

--8<-- "generated/signatures/RI.cmdDiscard.md"

## Example

```cpp
--8<-- "snippets/ri/textures.cpp:create-aliased"
```

```cpp
--8<-- "snippets/ri/textures.cpp:discard"
```

## The same in native code

=== "RI"

    ```cpp
    --8<-- "snippets/ri/textures.cpp:discard"
    ```

=== "Vulkan"

    ```cpp
    --8<-- "snippets/vulkan/textures.cpp:discard"
    ```

    What to watch for: transitioning **from `VK_IMAGE_LAYOUT_UNDEFINED`** (`UNDEFINED`) acts
    as the discard, allowing the driver to drop old contents and reinitialize compression
    metadata. Transitioning from the image's previous layout would preserve stale metadata.

=== "D3D12"

    ```cpp
    --8<-- "snippets/d3d12/textures.cpp:discard"
    ```

    What to watch for: with D3D12 enhanced barriers, a discard is a texture barrier from
    `D3D12_BARRIER_LAYOUT_UNDEFINED` with `D3D12_TEXTURE_BARRIER_FLAG_DISCARD`. Aliased
    render targets and depth-stencil textures **must** be initialized this way (or by a
    clear or copy) before use, or rendering may be corrupt on some GPUs.

## Rules and errors

- In validation builds, RI tracks resource placements in each memory block. If a texture is
  placed over bytes that another resource (alive or destroyed) previously occupied, and you
  use it as a rendering attachment, clear it, or write to it as a copy or resolve
  destination without calling `cmdDiscard` first, RI reports a **programmer error**:
  `<call>: the texture was placed over memory that held another resource; record cmdDiscard
  before its first use (P69; load operations do not count)` (where `<call>` is the command
  name, such as `cmdBeginRendering`). Shader accesses through bindless descriptors cannot be
  tracked and are not checked; release builds perform no placement checks.
- Do not call `cmdDiscard` inside a rendering section; doing so is a **programmer error**.
- Buffers need no discard.
- A new texture placed in fresh memory does not need `cmdDiscard`, because `createTexture`
  resets it once at creation.
- `cmdDiscard` discards only the subresource range covered by `view`, so pass the
  whole-texture view (`texture.view`) when a texture takes over aliased memory.

## Related decisions

- [P69](../design-notes/decisions.md#p69): why `cmdDiscard` is required after aliasing and
  how validation tracks placements.
- [P35](../design-notes/decisions.md#p35): the primitives a frame graph needs from RI,
  including `cmdDiscard`.
- [P68](../design-notes/decisions.md#p68): RI's layout transitions; a discard uses a full
  barrier on both sides.
