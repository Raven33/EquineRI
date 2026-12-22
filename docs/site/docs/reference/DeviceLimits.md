---
symbols: [RI::DeviceLimits]
---

# RI::DeviceLimits

## What it is

The `limits` field on a [`Device`](createDevice.md) (`device.limits`) reports the limits and
optional capabilities that RI's own functions depend on. [`RI::createDevice`](createDevice.md)
fills it in once and it never changes. To query any other GPU property or feature, use the
native API ([P60](../design-notes/decisions.md#p60)).

| Field | Meaning | Vulkan | D3D12 |
|---|---|---|---|
| `maxResourceDescriptors` | Maximum number of resource view slots in a [descriptor heap](descriptorHeap.md) | Smallest update-after-bind descriptor limit of the GPU (also checked with `vkGetDescriptorSetLayoutSupport`), capped at 1,000,000 | 1,000,000 (`D3D12_MAX_SHADER_VISIBLE_DESCRIPTOR_HEAP_SIZE_TIER_2`) |
| `maxSamplerDescriptors` | Maximum number of sampler slots in a [descriptor heap](descriptorHeap.md) | GPU's update-after-bind sampler limit, capped at 2048 | 2048 (`D3D12_MAX_SHADER_VISIBLE_SAMPLER_HEAP_SIZE`) |
| `maxRootDataSize` | Maximum bytes of [root data](../concepts/root-data.md) a pipeline's shaders may declare | `maxPushConstantsSize` (at least 128), capped at 256 (`kMaxRootDataSize`) | 256 (64 32-bit root constants) |
| `maxBufferViewSize` | Maximum bytes one read or read-write [buffer view](writeDescriptors.md) may cover, in addition to the `kMaxBufferViewElements` (`2^27`) element limit ([P106](../design-notes/decisions.md#p106)) | `maxStorageBufferRange` | No byte limit beyond the element limit: `kMaxBufferViewElements` × 2048 (the largest structure stride) |
| `maxConstantViewSize` | Maximum bytes one constant buffer view may cover ([P106](../design-notes/decisions.md#p106)) | `maxUniformBufferRange`, capped at 65,536 | 65,536 (4096 × 16 bytes) |
| `gpuUploadMemory` | Whether [`MemoryKind::eGPUUpload`](memory.md) can be allocated on this device | True when all of the largest device-local heap is host-visible (ReBAR) | `D3D12_FEATURE_DATA_D3D12_OPTIONS16::GPUUploadHeapSupported` |
| `timestampFrequency` | Number of [timestamp](timestamps.md) ticks per second | `1e9 / timestampPeriod` (where `timestampPeriod` is in nanoseconds per tick) | `ID3D12CommandQueue::GetTimestampFrequency` of the graphics queue |
| `meshShaders` | Whether task and mesh shaders ([`cmdDrawMesh`](cmdDraw.md)) are supported | `VK_EXT_mesh_shader` with `taskShader` and `meshShader` | `D3D12_OPTIONS7::MeshShaderTier` at least tier 1 |
| `geometryShaders` | Whether [geometry shaders](graphicsPipeline.md) are supported | `geometryShader` | Always supported |
| `tessellation` | Whether hull and domain shaders (`Topology::ePatchList`) are supported | `tessellationShader` | Always supported |
| `indirectRootData` | Whether indirect Level 2 ([`cmdExecuteIndirectWithRootData`](indirect.md)) is supported | `VK_EXT_device_generated_commands` (Vulkan 1.4 devices) | Always supported |
| `constantBuffers` | Whether [bindful constant buffers](cmdSetConstantBuffer.md) (`EQ_CONSTANT_BUFFER`, `cmdSetConstantBuffer`) are supported ([P112](../design-notes/decisions.md#p112)) | Push descriptors (Vulkan 1.4, or `VK_KHR_push_descriptor`) | Always supported |
| `rayTracing`, `accelerationStructureScratchAlignment` | Whether [inline ray tracing](raytracing.md) is supported, and the required byte alignment for acceleration structure scratch buffer offsets | `VK_KHR_acceleration_structure` + `VK_KHR_ray_query`, with acceleration structures accepted as a mutable descriptor type; `minAccelerationStructureScratchOffsetAlignment` (0 when unsupported) | Raytracing tier 1.1; 256 bytes |
| `samplerMinMax` | Whether [`Reduction::eMin` and `Reduction::eMax` samplers](writeSamplers.md) are supported | `samplerFilterMinmax` (Vulkan 1.2) | `D3D12_OPTIONS::TiledResourcesTier` at least 2 |
| `int64BufferAtomics` | Whether 64-bit integer atomics (`InterlockedAdd`, `InterlockedMin`, … on `uint64_t`/`int64_t`) are supported on buffers reached through the descriptor heap ([P105](../design-notes/decisions.md#p105)) | `shaderBufferInt64Atomics` and `shaderInt64` | `D3D12_OPTIONS11::AtomicInt64OnDescriptorHeapResourceSupported` and `D3D12_OPTIONS1::Int64ShaderOps` |
| `int64SharedAtomics` | Whether 64-bit integer atomics are supported on `groupshared` memory ([P105](../design-notes/decisions.md#p105)) | `shaderSharedInt64Atomics` and `shaderInt64` | `D3D12_OPTIONS9::AtomicInt64OnGroupSharedSupported` and `Int64ShaderOps` |
| `int64RawBufferAtomics` | Whether the 64-bit atomic methods of `RWByteAddressBuffer` (`InterlockedAdd64`, `InterlockedMin64`, `InterlockedCompareExchange64`, …) are supported ([P121](../design-notes/decisions.md#p121)). On SPIR-V they need a DXC with the fix, which no release has yet (`EQUINE_DXC_DIR`) | `int64BufferAtomics` and `shaderUntypedPointers` (`VK_KHR_shader_untyped_pointers`), since DXC reaches the buffer through untyped pointers | Equal to `int64BufferAtomics`: DXIL has the methods natively |
| `barycentrics` | Whether pixel shaders may read `SV_Barycentrics`, the weights of the triangle's vertices in the order the draw gives them | `fragmentShaderBarycentric` (`VK_KHR_fragment_shader_barycentric`) | `D3D12_OPTIONS3::BarycentricsSupported` |
| `computeDerivatives` | Whether compute shaders may take derivatives (`ddx`, `ddy`, `Sample` with an implicit level of detail), which shader model 6.6 defines over 2x2 quads of threads or groups of four | `computeDerivativeGroupQuads` and `computeDerivativeGroupLinear` (`VK_KHR_compute_shader_derivatives`), since DXC picks one after the group size | Always supported (shader model 6.6) |
| `signedRemainder` | Whether `%` on `int` gives C's remainder (the sign of the dividend) when an operand is negative; without it the result for negative operands is undefined, and NVIDIA returns the unsigned remainder | `maintenance8` (`VK_KHR_maintenance8`), which makes `OpSRem` and `OpSMod` follow the SPIR-V definition | Always supported (DXIL `srem`) |
| `maximalReconvergence` | Whether lanes that part at a branch or in a loop are sure to rejoin where the HLSL source shows it, so wave operations and group barriers after it see every lane | `shaderMaximalReconvergence` (`VK_KHR_shader_maximal_reconvergence`), which RI's compile options ask for in every shader | Never: HLSL leaves it to the driver |
| `workGraphs` | Whether [work graphs](workgraphs.md) are supported | Never (D3D12 only) | `D3D12_OPTIONS21::WorkGraphsTier` at least 1.0 |
| `depthResolveModes`, `stencilResolveModes` | Bitmask of supported depth and stencil [resolve](resolve.md) modes, with one bit per mode via `resolveModeBit(mode)` | `VkPhysicalDeviceDepthStencilResolveProperties` | Programmable sample positions tier 2: depth average/min/max, stencil min/max |

If a shader uses 64-bit integer atomics when `int64BufferAtomics` or `int64SharedAtomics` is
`false`, pipeline creation fails with a **programmer error** in validation builds. On D3D12,
RI reads the atomic usage from the DXIL bytecode and names the offending shader stage; on
Vulkan, the Vulkan validation layer reports the violation ([P105](../design-notes/decisions.md#p105)).

On Vulkan, a SPIR-V shader that declares the `UntypedPointersKHR` capability, as DXC's
`RWByteAddressBuffer` 64-bit atomics do, also fails pipeline creation with a programmer error in
validation builds when the device lacks `shaderUntypedPointers`, that is when
`int64RawBufferAtomics` is `false` on a device with `int64BufferAtomics`
([P121](../design-notes/decisions.md#p121)). AMD's Windows Vulkan driver lacks the extension; a
`RWStructuredBuffer<uint64_t>` (`int64BufferAtomics`) works everywhere. Why Vulkan needs the extension, and the portable form:
[64-bit atomics on RWByteAddressBuffer](../concepts/shaders.md#64-bit-atomics-on-rwbyteaddressbuffer).

## Signature

--8<-- "generated/signatures/RI.DeviceLimits.md"

## Example

```cpp
--8<-- "snippets/ri/compute.cpp:limits"
```

## The same in native code

=== "RI"

    ```cpp
    --8<-- "snippets/ri/compute.cpp:limits"
    ```

=== "Vulkan"

    The limits come from `VkPhysicalDeviceLimits` and `VkPhysicalDeviceVulkan12Properties`
    (`maxDescriptorSetUpdateAfterBind*`, `maxPerStageDescriptorUpdateAfterBind*`), and from
    the memory heaps and types for `gpuUploadMemory`. RI also checks with
    `vkGetDescriptorSetLayoutSupport` that a heap of the maximum size can be created.
    The timestamp period is `VkPhysicalDeviceLimits::timestampPeriod`.

=== "D3D12"

    The descriptor heap limits are fixed by resource binding tier 3
    (`D3D12_MAX_SHADER_VISIBLE_DESCRIPTOR_HEAP_SIZE_TIER_2`,
    `D3D12_MAX_SHADER_VISIBLE_SAMPLER_HEAP_SIZE`). A root signature holds up to 64 32-bit
    values (256 bytes). `gpuUploadMemory` comes from
    `D3D12_FEATURE_DATA_D3D12_OPTIONS16::GPUUploadHeapSupported`. Because timestamp frequency
    belongs to a command queue in D3D12, RI queries its graphics queue.

## Rules and errors

- Requesting a descriptor heap with more resource or sampler slots than
  `maxResourceDescriptors` or `maxSamplerDescriptors` is a **programmer error** in
  [`createDescriptorHeap`](descriptorHeap.md).
- A pipeline or work graph whose shaders declare more root data than `maxRootDataSize` fails
  [`createComputePipeline`](pipeline.md), [`createGraphicsPipeline`](graphicsPipeline.md), or
  [`createWorkGraph`](workgraphs.md) with an **unsupported** error.
- Allocating [`MemoryKind::eGPUUpload`](memory.md) when `gpuUploadMemory` is `false` fails
  [`allocateMemory`](memory.md) with an **unsupported** error.
- Writing a buffer view larger than `maxBufferViewSize` (for read or read-write views) or
  `maxConstantViewSize` (for constant buffer views) is a **programmer error** in
  [`writeDescriptors`](writeDescriptors.md) in validation builds.
- `timestampFrequency` is stored on `DeviceLimits` while RI has only a single queue; it will
  move to the queue type when multiple queues are added
  ([P71](../design-notes/decisions.md#p71)). Only differences between timestamps are
  meaningful.

## Related decisions

- [P59](../design-notes/decisions.md#p59): heap sizes within limits RI reports.
- [P44](../design-notes/decisions.md#p44): root data size.
- [P32](../design-notes/decisions.md#p32): `eGPUUpload` availability.
- [P94](../design-notes/decisions.md#p94): the limits' values.
- [P71](../design-notes/decisions.md#p71): the timestamp frequency is a device query.
- [P106](../design-notes/decisions.md#p106): buffer view sizes.
