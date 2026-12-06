---
symbols: [RI::formatSupported]
---

# RI::formatSupported

## What it does

Not every GPU supports every texture format for every use. `RI::formatSupported(device, format, usage, samples)` checks whether a texture of `format` can be created on `device` with **every** usage flag in `usage` and with `samples` samples per texel (`1` by default) ([P58](../design-notes/decisions.md#p58)). It only queries device capabilities and creates no GPU resources.

Call `RI::formatSupported` before relying on a format, usage, or sample count that varies between GPUs, and choose a fallback when it returns `false`:

- `Format::eD24UnormS8Uint` is not supported on AMD GPUs with Vulkan; fall back to `Format::eD32FloatS8Uint`.
- Storage use (`TextureUsage::eStorage`) of 8-bit and packed formats, as well as MSAA sample counts above 4, vary between GPUs. 4 samples is Vulkan's guaranteed count for color and depth attachments; on D3D12 check 32-bit-per-channel formats (`eRGBA32Float`) before relying on 4.

Formats that every GPU at RI's hardware floor supports for a given use (such as `Format::eRGBA8Unorm` render targets or `Format::eD32Float` depth textures) do not need to be queried.

## Signature

--8<-- "generated/signatures/RI.formatSupported.md"

## Example

```cpp
--8<-- "snippets/ri/textures.cpp:format-supported"
```

## The same in native code

=== "RI"

    ```cpp
    --8<-- "snippets/ri/textures.cpp:format-supported"
    ```

=== "Vulkan"

    ```cpp
    --8<-- "snippets/vulkan/textures.cpp:format-supported"
    ```

    ```cpp
    --8<-- "snippets/vulkan/textures.cpp:check-format"
    ```

    What to watch for: `optimalTilingFeatures` reports which usages a format supports on its own, whereas supported sample counts and image size limits require a separate query for a specific image configuration (`vkGetPhysicalDeviceImageFormatProperties2`), which RI also calls.

=== "D3D12"

    ```cpp
    --8<-- "snippets/d3d12/textures.cpp:check-format"
    ```

    What to watch for: `Support1` and `Support2` are bitmasks. Sampled depth textures are checked using the shader-readable format of the same bit layout (for example, `DXGI_FORMAT_R32_FLOAT` for `DXGI_FORMAT_D32_FLOAT`), and MSAA sample counts above 1 require checking `D3D12_FEATURE_MULTISAMPLE_QUALITY_LEVELS`.

## Rules and errors

- Usage mapping: `TextureUsage::eSampled` requires sampled shader reads, `TextureUsage::eStorage` requires typed storage writes, `TextureUsage::eRenderTarget` requires color-attachment support, and `TextureUsage::eDepthStencil` requires depth-stencil attachment support. On Vulkan, `TextureUsage::eCopySrc` also requires transfer-source support, and `TextureUsage::eCopyDst`, `TextureUsage::eStorage`, `TextureUsage::eRenderTarget`, and `TextureUsage::eDepthStencil` also require transfer-destination support (because RI's clears use transfer writes).
- `Format::eUndefined` is never supported and always returns `false`.
- `RI::createTexture` does not check `RI::formatSupported`: if you create a texture with an unsupported combination, the native creation call (`vkCreateImage` or `CreatePlacedResource2`) or the backend validation layer fails. Call `RI::formatSupported` first.

## Related decisions

- [P58](../design-notes/decisions.md#p58): (2) a format/usage support query, with unsupported
  combinations failing clearly.
- [P11](../design-notes/decisions.md#p11): asymmetric features go through a capability query.
