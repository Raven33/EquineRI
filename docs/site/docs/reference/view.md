---
symbols: [RI::createView, RI::destroyView, RI::TextureView, RI::TextureViewDesc, RI::Aspect, RI::kAllMips, RI::kAllLayers]
---

# RI::createView, RI::destroyView

## What it does

A **view** (`RI::TextureView`) selects part of a texture—a mip range, a layer or depth-slice
range, and an aspect—interpreted in a single format ([P73](../design-notes/decisions.md#p73)).
Operations on textures take a view rather than a texture directly, including
[rendering attachments](cmdBeginRendering.md), [descriptors](writeDescriptors.md),
[clears](cmdClear.md), and [discards](cmdDiscard.md).

Every texture already comes with `texture.view`, which covers the whole texture in its own
format. When you need a subset of mips, layers, or aspects, or a different format, call
`RI::createView(device, texture, desc)` once to create a view, and
`RI::destroyView(device, view)` to destroy it when you are done. RI keeps no hidden cache of
views and never creates them implicitly.

All fields in `TextureViewDesc` are optional (a default-initialized `TextureViewDesc` selects
the whole texture in its own format):

- `format`: `Format::eUndefined` (default) uses the texture's own format. Any other format must
  be the texture's format or one listed in its `TextureDesc::viewFormats`
  ([P74](../design-notes/decisions.md#p74)).
- `baseMip`, `mipCount`: the mip range starting at `baseMip` (default `0`). `kAllMips`
  (default) selects every mip from `baseMip` to the last mip of the texture.
- `baseLayer`, `layerCount`: the array layer range starting at `baseLayer` (default `0`).
  `kAllLayers` (default) selects every layer from `baseLayer` to the end.
    - For a [3D texture](texture.md#shapes), `baseLayer` and `layerCount` select depth slices
      of the view's first mip (`baseMip`). Only render targets use this slice range (shader
      views always access the whole volume), and a view that selects a subset of depth slices
      must cover only one mip (`mipCount = 1`).
    - For a cube texture, a view whose layer range starts on a multiple of 6 and covers a
      non-zero multiple of 6 layers (whole cubes) reads in shaders as a cube or cube array;
      any other layer range reads as a 2D array ([shapes](texture.md#shapes)).
- `aspect`: which part of a texture the view covers.

| `Aspect` | Covers |
|---|---|
| `eDefault` | Color for color formats; depth **and** stencil for depth-stencil formats (depth only if the format has no stencil) |
| `eColor` | Color (color formats only) |
| `eDepth` | Depth only (depth formats only) |
| `eStencil` | Stencil only (formats with stencil only) |

The returned `RI::TextureView` exposes `format`, `width`, `height`, and `samples`. `width`
and `height` are the dimensions of the view's first mip (`baseMip`), clamped to at least 1—for
example, a view starting at mip 2 of a 1024×1024 texture has `width = 256` and `height = 256`.

## Signature

--8<-- "generated/signatures/RI.createView.md"

--8<-- "generated/signatures/RI.destroyView.md"

--8<-- "generated/signatures/RI.TextureView.md"

--8<-- "generated/signatures/RI.TextureViewDesc.md"

--8<-- "generated/signatures/RI.Aspect.md"

--8<-- "generated/signatures/RI.kAllMips.md"

--8<-- "generated/signatures/RI.kAllLayers.md"

## Example

```cpp
--8<-- "snippets/ri/textures.cpp:create-views"
```

## The same in native code

=== "RI"

    ```cpp
    --8<-- "snippets/ri/textures.cpp:create-views"
    ```

=== "Vulkan"

    ```cpp
    --8<-- "snippets/vulkan/textures.cpp:create-view-function"
    ```

    ```cpp
    --8<-- "snippets/vulkan/textures.cpp:create-views"
    ```

    What to watch for: Unlike RI textures, a `VkImage` has no built-in default view; you must
    create a `VkImageView` for every use. Creating a view in a different format requires
    `VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT` on the image (and preferably
    `VkImageFormatListCreateInfo` so drivers can keep compression). If the view's format does
    not support a usage the image has (for example, sRGB formats cannot be used as storage
    images), you must drop that usage with `VkImageViewUsageCreateInfo`—RI handles this
    automatically.

=== "D3D12"

    ```cpp
    --8<-- "snippets/d3d12/textures.cpp:create-views"
    ```

    ```cpp
    --8<-- "snippets/d3d12/textures.cpp:write-descriptors"
    ```

    What to watch for: D3D12 has no separate view objects, only descriptors: render-target
    views (RTVs) and depth-stencil views (DSVs) live in CPU-only descriptor heaps, while shader
    resource views (SRVs) and unordered access views (UAVs) live in shader-visible heaps. When
    you call `createView`, RI allocates and creates the RTV or DSV descriptors allowed by the
    texture's usage (two DSVs for depth-stencil textures: one writable and one read-only).
    Shader descriptors (SRVs and UAVs) are written later by
    [`writeDescriptors`](writeDescriptors.md).

## Rules and errors

- A format that is neither the texture's format nor listed in its `viewFormats` is a
  **programmer error** in every build: `createView: format ... is not the texture's format or
  one of its viewFormats (P74)`.
- In validation builds, a view format must have the same size per texel as the texture's
  format (**programmer error**). On Vulkan, validation builds also check that `mipCount` and
  `layerCount` are non-zero and that the mip and layer ranges lie within the texture
  (**programmer error**).
- For a 3D texture, a view that selects a subset of depth slices must cover one mip
  (`mipCount = 1`; **programmer error** in validation builds).
- Requesting an aspect the format does not have (such as `Aspect::eDepth` on a color texture)
  is a **programmer error** (reported on Vulkan).
- Shaders cannot read a view that includes both depth and stencil: create a view with
  `Aspect::eDepth` or `Aspect::eStencil` instead (`writeDescriptors` reports a **programmer
  error** on Vulkan if both are present).
- A rendering attachment view must cover a single mip (`mipCount = 1`).
- Destroy every view you created with `RI::destroyView` before destroying its texture, and
  only after the GPU has finished using it. Do not pass `texture.view` to `RI::destroyView`;
  `RI::destroyTexture` destroys it automatically.

## Related decisions

- [P73](../design-notes/decisions.md#p73): explicit views, a whole-texture view per texture.
- [P74](../design-notes/decisions.md#p74): format reinterpretation through listed view formats.
- [P87](../design-notes/decisions.md#p87): descriptors take texture views through `.texture`.
