# Textures and views

## What a texture is

A **texture** is GPU memory arranged as a 2D or 3D grid of texels (and optionally multiple mip levels, array layers, or cube faces), in a **format** such as `eRGBA8Unorm` or `eD32Float`. Unlike a buffer, its bytes are stored in a driver-chosen layout and are often **compressed** in ways shaders do not see. Depending on its usage flags, shaders can sample it with filtering or read and write individual texels, and the GPU can render into it.

In RI, a texture is created like a buffer: you describe it, ask how much memory it needs, and place it in a [memory block](memory.md) you allocated ([P31](../design-notes/decisions.md#p31)):

```cpp
--8<-- "snippets/ri/textures.cpp:texture-desc"
```

```cpp
--8<-- "snippets/ri/textures.cpp:requirements"
```

```cpp
--8<-- "snippets/ri/textures.cpp:create-textures"
```

Call [`textureRequirements`](../reference/textureRequirements.md) to get the size, alignment, and compatible memory kinds for a texture; in practice, textures usually fit only `eGPU` memory (on D3D12, `eGPU` is the only kind allowed).

## Usage flags

The `usage` flags declare everything the texture will be used for ([P58](../design-notes/decisions.md#p58)):

| `TextureUsage` | Lets you |
|---|---|
| `eSampled` | sample or read it in shaders through a `ReadView` (`Texture2D<T>`) |
| `eStorage` | read and write it in shaders through a `ReadWriteView` (`RWTexture2D<T>`) |
| `eRenderTarget` | render to it as a color attachment |
| `eDepthStencil` | use it as a depth (and stencil) attachment |
| `eCopySrc` / `eCopyDst` | copy from / to it ([copies](../reference/copies.md)) |
| `eReadOnlyDepthSampling` | sample a depth texture during a [read-only depth section](rendering.md#read-only-depth) (requires a depth format with `eSampled` and `eDepthStencil`) |

Set every usage flag you need, and no more. Extra flags can disable driver compression, increase the memory size returned by `textureRequirements`, and change the internal layout the texture rests in between operations (see [Image layouts are RI's business](layouts.md)). Before creating a texture, you can call [`formatSupported`](../reference/formatSupported.md) to check whether the GPU supports a format for your chosen usage flags and sample count.

## View formats and compression

A texture's texels can be reinterpreted in another format with the same texel size (bytes per texel)—for example, `eRGBA8Unorm` as `eRGBA8Srgb` (so shaders decode sRGB on read), or `eR32Uint` as `eR32Float`. List those extra formats in `viewFormats` when you create the texture ([P74](../design-notes/decisions.md#p74)).

Leave `viewFormats` empty when you do not need format reinterpretation, which is the default. Drivers can compress textures whose format never changes, and giving an exact `viewFormats` list lets them keep compression when possible. Creating a view in a format not listed in `viewFormats` (other than the texture's own format) is a **programmer error** in every build.

## Views

A **view** names part of a texture in one format: a range of mips, a range of layers (or depth slices for 3D textures), and an aspect ([P73](../design-notes/decisions.md#p73)). Every operation that uses a texture takes a `TextureView`: rendering attachments, descriptors, copies, clears, and discards.

Every texture comes with a ready-made view: `texture.view`, which covers the **whole texture** in its own format. Create additional views once when you need them with [`createView`](../reference/view.md), and destroy them with `destroyView` before destroying the texture:

```cpp
--8<-- "snippets/ri/textures.cpp:create-views"
```

A `TextureView` reports its `format`, `width` and `height` (of its first mip), and `samples`.

## Aspects: color, depth, stencil

A depth-stencil texture holds two **aspects**: depth and stencil. By default (`Aspect::eDefault`), a view covers both, which is what a depth-stencil attachment needs. Shaders can read only one aspect at a time, so a shader-readable view of a depth-stencil texture must specify `Aspect::eDepth` or `Aspect::eStencil`. A depth-only format (`eD16Unorm`, `eD32Float`) has only a depth aspect, so its default view (`texture.view`) can be sampled directly.

## In shaders

Texture views go into the same descriptor heap as buffer views, through `.texture` ([`writeDescriptors`](../reference/writeDescriptors.md)):

```cpp
--8<-- "snippets/ri/textures.cpp:write-descriptors"
```

The shader indexes the descriptor heap with the slot, just like for buffers:

```hlsl
Texture2D<float4> albedo = ResourceDescriptorHeap[root.albedoSlot];
RWTexture2D<float4> target = ResourceDescriptorHeap[root.targetSlot];
```

Shaders read and write textures without layout transitions or declared resource states (you still use `cmdBarrier` to synchronize writes before reads).

The view decides the HLSL type ([`writeDescriptors`](../reference/writeDescriptors.md)):

| View of | Read (`ReadView`) | Write (`ReadWriteView`) |
|---|---|---|
| one layer | `Texture2D<T>` | `RWTexture2D<T>` |
| several layers | `Texture2DArray<T>` | `RWTexture2DArray<T>` |
| a multisampled texture | `Texture2DMS<T>` (`Texture2DMSArray<T>` with layers), read sample by sample with `.Load(coord, sample)` | — |
| whole cubes | `TextureCube<T>` (`TextureCubeArray<T>`) | `RWTexture2DArray<T>` (six faces per cube) |
| a 3D texture | `Texture3D<T>` | `RWTexture3D<T>` |

A `ReadWriteView` writes **one mip**: give it a view of one mip ([`createView`](../reference/view.md)),
one view per mip you write, as for mip generation. A `ReadView` may cover any mip range.

**Linear filtering** depends on the format: every format in the table below filters on
D3D12, but on Vulkan the 32-bit float formats (`eR32Float`, `eRG32Float`, `eRGBA32Float`)
filter linearly only on some GPUs, and `formatSupported` cannot ask about filtering. Use a
16-bit float format, or point sampling with filtering in the shader, when a 32-bit texture
must be filtered portably.

## Discard and aliasing

Two textures (or a texture and a buffer) can be placed over the **same bytes** of memory if they are never used at the same time—for example, two scratch textures for a blur, or the G-buffer of one pass and the bloom chain of the next. This is **aliasing**, and it saves memory.

A texture that takes over memory previously used by another resource starts with garbage in both its texels and its hidden compression metadata, which the GPU trusts. A load operation (`eClear`, `eDontCare`) does not reset that metadata. Before the **first use** of such a texture, record [`cmdDiscard`](../reference/cmdDiscard.md) ([P69](../design-notes/decisions.md#p69)):

```cpp
--8<-- "snippets/ri/textures.cpp:discard"
```

The rule is simple: if any other resource was ever placed over any byte of the texture's memory, discard the texture before using it, in the command list where it takes over the memory. Because `cmdDiscard` drops the texture's contents, never discard a texture whose texels you still need. Buffers do not need to be discarded.

A texture placed in fresh memory does not need `cmdDiscard`, because [`createTexture`](../reference/texture.md) resets its metadata once when creating it.

**Validation check.** In validation builds, RI tracks every placement in each memory block. When a texture placed over bytes that another resource occupied (alive or destroyed) is used as an attachment, cleared, or written as a copy destination before being discarded, RI reports a **programmer error**:
`cmdBeginRendering: the texture was placed over memory that held another resource; record cmdDiscard before its first use (P69; load operations do not count)`. Shader uses are invisible under bindless descriptors and are not checked. Release builds track nothing.

## Formats

| Kind | Formats |
|---|---|
| 8-bit color | `eR8Unorm`, `eRG8Unorm`, `eRGBA8Unorm`, `eRGBA8Srgb`, `eBGRA8Unorm`, `eBGRA8Srgb` |
| packed color | `eRGB10A2Unorm`, `eR11G11B10Float` |
| float color | `eR16Float`, `eRG16Float`, `eRGBA16Float`, `eR32Float`, `eRG32Float`, `eRGBA32Float` |
| integer color | `eR32Uint`, `eRG32Uint`, `eRGBA32Uint` |
| depth | `eD16Unorm`, `eD32Float` |
| depth and stencil | `eD24UnormS8Uint` (not on AMD Vulkan), `eD32FloatS8Uint` |

`RI::isDepthFormat`, `RI::hasStencil`, and `RI::bytesPerTexel` (which returns `0` for depth and depth-stencil formats; use `RI::copyBytesPerTexel` for copy layouts) let you query a format's properties.

## Related decisions

- [P31](../design-notes/decisions.md#p31): placed resources.
- [P58](../design-notes/decisions.md#p58): usage flags, the requirements and format queries.
- [P73](../design-notes/decisions.md#p73): views and the whole-texture view.
- [P74](../design-notes/decisions.md#p74): view formats.
- [P69](../design-notes/decisions.md#p69): discard.
- [P16](../design-notes/decisions.md#p16): no layouts.
