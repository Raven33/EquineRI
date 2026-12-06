---
symbols: [RI::writeSamplers, RI::SamplerWrite, RI::SamplerDesc, RI::Filter, RI::AddressMode, RI::BorderColor, RI::Reduction]
---

# RI::writeSamplers

## What it does

`RI::writeSamplers(device, heap, writes)` writes **sampler descriptions** into the heap's
**sampler** slots ([P87](../design-notes/decisions.md#p87)). Each `RI::SamplerWrite` names a slot
and a `RI::SamplerDesc`. There is no sampler object to create or destroy: you write the
description where shaders read it, and writes take effect immediately with no separate commit
step.

A [`DescriptorHeap`](descriptorHeap.md) holds two heaps with separate slot numbers:
[`writeDescriptors`](writeDescriptors.md) fills the resource heap (`ResourceDescriptorHeap[i]`
in HLSL), and `writeSamplers` fills the sampler heap (`SamplerDescriptorHeap[i]`). Create the
heap with `samplerCount` slots.

`SamplerDesc`:

| Field | Meaning | Default |
|---|---|---|
| `minFilter`, `magFilter`, `mipFilter` | `eNearest` or `eLinear` | `eLinear` |
| `addressU`, `addressV`, `addressW` | `eRepeat`, `eMirror`, `eClamp` (to the edge), `eBorder` | `eRepeat` |
| `mipLodBias`, `minLod`, `maxLod` | level-of-detail bias and clamp | `0`, `0`, `1000` (all mips) |
| `maxAnisotropy` | `1` (off) to `16`; when above `1`, min, mag, and mip filtering are forced to linear. Every desktop GPU honours 16 (D3D12 requires it; Vulkan GPUs with `samplerAnisotropy`, which RI turns on, allow at least 16) | `1` |
| `compare` | comparison function for shadow-map sampling (`SamplerComparisonState`) | none |
| `border` | `eTransparentBlack`, `eOpaqueBlack`, `eOpaqueWhite`, used when an address mode is `eBorder` | `eTransparentBlack` |
| `reduction` | how filtered texels combine: `eAverage`, or `eMin` / `eMax` when `device.limits.samplerMinMax` is true | `eAverage` |

## Signature

--8<-- "generated/signatures/RI.writeSamplers.md"

--8<-- "generated/signatures/RI.SamplerDesc.md"

## Example

```cpp
RI::DescriptorHeap heap = RI::createDescriptorHeap(device, {.resourceCount = 1024, .samplerCount = 16});
RI::writeSamplers(device, heap, {
    {.slot = 0, .sampler = {}},                                            // linear, repeat
    {.slot = 1, .sampler = {.maxAnisotropy = 16}},                         // anisotropic
    {.slot = 2, .sampler = {.addressU = RI::AddressMode::eClamp,
                            .addressV = RI::AddressMode::eClamp,
                            .compare = RI::CompareOp::eLess}},              // shadow map
});
```

```hlsl
Texture2D<float4> albedo = ResourceDescriptorHeap[root.albedoSlot];
SamplerState linearRepeat = SamplerDescriptorHeap[0];
float4 color = albedo.Sample(linearRepeat, uv);
```

## How RI does it

- **Vulkan**: RI creates one `VkSampler` per distinct `SamplerDesc` on first use and caches it
  on the device until the device is destroyed, so writing the same description again reuses
  the existing `VkSampler`. `writeSamplers` updates the descriptor in the heap's sampler
  descriptor set (set 1, binding 0). When `reduction` is `eMin` or `eMax`, RI chains
  `VkSamplerReductionModeCreateInfo` (requires `samplerFilterMinmax`).
- **D3D12**: RI calls `CreateSampler` to write each descriptor directly into the
  shader-visible sampler heap. The D3D12 filter encodes both the filtering mode and the
  reduction type (comparison, minimum, or maximum). Min/max reduction requires D3D12 tiled
  resources tier 2 (`device.limits.samplerMinMax`).

## Rules and errors

- Every `slot` must be less than the heap's `samplerCount` (**programmer error** in
  validation builds).
- In validation builds, RI also reports a **programmer error** if `maxAnisotropy` is outside
  `1` to `16`, if `minLod` is greater than `maxLod`, if `compare` is set together with
  `Reduction::eMin` or `Reduction::eMax`, or if `Reduction::eMin` or `Reduction::eMax` is
  used when `device.limits.samplerMinMax` is false.
- Vulkan drivers cap the number of distinct `VkSampler` objects per device
  (`maxSamplerAllocationCount`, often 4000); creating a new distinct sampler once that limit
  is reached reports an **unsupported** error.
- Never overwrite a slot that GPU work in flight may read; wait for its
  [timeline point](../concepts/timeline.md) first ([P59](../design-notes/decisions.md#p59)).

## Related decisions

- [P87](../design-notes/decisions.md#p87): descriptor kinds; samplers.
- [P94](../design-notes/decisions.md#p94): the sampler heap is set 1 on Vulkan.
