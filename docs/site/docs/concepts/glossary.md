# Vulkan and D3D12 to RI

A conversion chart: each Vulkan and D3D12 concept, its RI counterpart, and how RI maps it. Use
it to read RI with Vulkan or D3D12 in mind, or to port code to RI. "—" means the concept has
no RI form: RI hides it, or leaves it to [native access](../native/index.md).

Features RI v1 does not have at all, with what to do instead, are listed at the end:
[Not in RI v1](#not-in-ri-v1).

## Devices and setup

| Vulkan | D3D12 | RI | How RI maps it |
|---|---|---|---|
| `VkInstance` | `IDXGIFactory` | — | Hidden: each device makes its own ([P92](../design-notes/decisions.md#p92)). |
| `VkPhysicalDevice` | `IDXGIAdapter` | [`RI::Gpu`](../reference/Gpu.md), [`listGpus`](../reference/listGpus.md) | A portable description; `gpu.id` is the device UUID / adapter LUID. |
| `VkDevice` | `ID3D12Device` | [`RI::Device`](../reference/createDevice.md) | Every feature the GPU reports is enabled (except robustness and capture/replay), along with the extensions RI uses. |
| Features, properties, limits | `CheckFeatureSupport` | [`device.limits`](../reference/DeviceLimits.md) | Flags for asymmetric features and the limits RI needs ([P11](../design-notes/decisions.md#p11)). |
| `vkGetPhysicalDeviceFormatProperties` | `CheckFeatureSupport(FORMAT_SUPPORT)` | [`formatSupported`](../reference/formatSupported.md) | Per format, usage, and sample count. |
| `VkQueue` (graphics) | `ID3D12CommandQueue` (direct) | `device.graphicsQueue` | One queue in v1 ([P37](../design-notes/decisions.md#p37)). |
| Validation layer, GPU-AV | Debug layer, GBV | `EQUINE_VALIDATION` builds | Both turned on with RI's own checks ([P21](../design-notes/decisions.md#p21)). |

## Memory and resources

| Vulkan | D3D12 | RI | How RI maps it |
|---|---|---|---|
| `VkDeviceMemory` | `ID3D12Heap` | [`RI::Memory`](../reference/memory.md) | A block of one [memory kind](memory.md); you place resources in it ([P31](../design-notes/decisions.md#p31)). |
| Memory types (`DEVICE_LOCAL`, `HOST_VISIBLE`, …) | Heap types (`DEFAULT`, `UPLOAD`, `READBACK`, `GPU_UPLOAD`) | `MemoryKind` (`eGPU`, `eUpload`, `eReadback`, `eGPUUpload`) | RI picks the native type per kind ([P32](../design-notes/decisions.md#p32)). |
| `vkMapMemory` | `ID3D12Resource::Map` | `memory.mapped`, `buffer.mapped` | Every kind except `eGPU` (`eUpload`, `eReadback`, `eGPUUpload`) stays mapped for its lifetime ([P33](../design-notes/decisions.md#p33)). |
| `vkGet*MemoryRequirements` | `GetResourceAllocationInfo` | [`bufferRequirements`](../reference/bufferRequirements.md), [`textureRequirements`](../reference/textureRequirements.md) | Size, alignment, and the kinds that can hold it. |
| `VkBuffer` + `vkBindBufferMemory` | `CreatePlacedResource` (buffer) | [`RI::Buffer`](../reference/buffer.md) | Placed at an offset you choose; always has a GPU address. |
| `vkGetBufferDeviceAddress` | `GetGPUVirtualAddress` | `buffer.gpuAddress` | Always available ([P61](../design-notes/decisions.md#p61)). |
| `VkImage` + `vkBindImageMemory` | `CreatePlacedResource` (texture) | [`RI::Texture`](../reference/texture.md) | Usage flags decide its hidden resting layout ([P58](../design-notes/decisions.md#p58)). |
| Buffer and image usage flags | Resource flags | `BufferUsage`, `TextureUsage` | Explicit; `TextureUsage` also selects the texture's resting layout. |
| `VK_IMAGE_TYPE_3D`, `CUBE_COMPATIBLE` | `TEXTURE3D`, `TEXTURECUBE` views | `TextureShape::e3D`, `eCube` | Cubes are 6 layers per cube; views of whole cubes read as cubes ([shapes](../reference/texture.md#shapes)). |
| `VkImageView` | SRV / UAV / RTV / DSV | [`RI::TextureView`](../reference/view.md) | One view object; RI makes the RTV/DSV descriptors it needs ([P73](../design-notes/decisions.md#p73)). |
| Dedicated allocation | Committed resource | — | Not in RI; allocate an `RI::Memory` block for that single resource. |
| Sparse binding | Reserved resources | — | Not in v1. |

## Descriptors and binding

| Vulkan | D3D12 | RI | How RI maps it |
|---|---|---|---|
| Descriptor set + layout + pool | Shader-visible descriptor heap | [`RI::DescriptorHeap`](../reference/descriptorHeap.md) | One resource heap and one sampler heap; shaders index them (`ResourceDescriptorHeap[i]`) ([P94](../design-notes/decisions.md#p94)). |
| `vkUpdateDescriptorSets` | `CreateShaderResourceView` … into a heap | [`writeDescriptors`](../reference/writeDescriptors.md) | You choose the slot ([P42](../design-notes/decisions.md#p42)). |
| Sampled image / storage buffer (read) | SRV | `RI::ReadView` | |
| Storage image / storage buffer | UAV | `RI::ReadWriteView` | |
| Uniform buffer | CBV | `RI::ConstantBufferView` | |
| Dynamic uniform buffer (dynamic offset) | Root CBV | One `ConstantBufferView` per range, each in its own slot | Write one view per object (or per frame) up front and pass the slot in root data per draw; a view is cheap and slots are many. |
| `minUniformBufferOffsetAlignment` | `D3D12_CONSTANT_BUFFER_DATA_PLACEMENT_ALIGNMENT` | 256 bytes | A `ConstantBufferView` starts at a multiple of 256 bytes on every backend (Vulkan caps the limit at 256, so this always suffices) ([descriptors](descriptors.md)). |
| Combined image sampler | SRV + sampler | A `ReadView` slot and a sampler slot | Two heap indices in root data; the shader samples `Texture2D` with `SamplerState` from `SamplerDescriptorHeap`. |
| Acceleration structure descriptor | SRV (raytracing AS) | `RI::AccelerationStructureView` | |
| `VkSampler` | Sampler descriptor | `RI::SamplerDesc`, [`writeSamplers`](../reference/writeSamplers.md) | No sampler object: the description goes into a sampler-heap slot; Vulkan samplers are cached per description. |
| `vkCmdBindDescriptorSets` | `SetDescriptorHeaps` | [`cmdSetHeap`](../reference/cmdSetHeap.md) | Call before the first `cmdSetPipeline` in the command list ([P94](../design-notes/decisions.md#p94)). |
| Push constants | Root constants | **Root data**, [`cmdSetRootData`](../reference/cmdSetRootData.md) | Declared in the shader with `EQ_ROOT_DATA` ([root data](root-data.md)). |
| Push descriptors | Root descriptors | — | Write the view into a heap slot (each draw's own slot, or per frame) and pass the slot in root data. |
| `VkPipelineLayout` | Root signature | — | Built by RI from the shader ([P44](../design-notes/decisions.md#p44)). |
| Bound vertex buffers | Vertex buffer views | — | Vertex pulling: read vertices from buffers in the shader ([P39](../design-notes/decisions.md#p39)). |
| Vertex input rate `INSTANCE` | `D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA` | — | Read per-instance data from a buffer by `SV_InstanceID` (+ `SV_StartInstanceLocation` for the first instance, [cmdDraw](../reference/cmdDraw.md)). |
| `vkCmdBindIndexBuffer` | `IASetIndexBuffer` | [`cmdSetIndexBuffer`](../reference/cmdDraw.md) | |

## Pipelines and shaders

| Vulkan | D3D12 | RI | How RI maps it |
|---|---|---|---|
| SPIR-V `VkShaderModule` | DXIL bytecode | `RI::Bytecode` | RI takes bytecode only; one HLSL source, compiled for both ([compiling shaders](shaders.md)). |
| Compute pipeline | Compute PSO | [`createComputePipeline`](../reference/pipeline.md) | |
| Graphics pipeline (dynamic rendering) | Graphics PSO | [`createGraphicsPipeline`](../reference/graphicsPipeline.md) | Formats, blend, depth, stencil (reference included), cull, topology. |
| Mesh / task pipeline | Mesh shader PSO | `createGraphicsPipeline` with task and mesh shaders | `device.limits.meshShaders`. |
| Tessellation, geometry shaders | HS, DS, GS | `hull`, `domain`, `geometry` in `GraphicsPipelineDesc` | `device.limits.tessellation`, `geometryShaders` ([P102](../design-notes/decisions.md#p102)). |
| Polygon mode, depth bias, depth clamp | `FillMode`, `DepthBias`, `DepthClipEnable` | `fill`, `depthBias`, `depthClamp` | Fixed in the pipeline. |
| Dynamic state | Command-list state | — | Fixed in the pipeline ([P38](../design-notes/decisions.md#p38)), except viewport, scissor, and stencil reference: viewport and scissor start at the attachment size and stencil reference starts at the pipeline's value until [`cmdSetViewport`, `cmdSetScissor`, `cmdSetStencilReference`](../reference/cmdSetViewport.md) override them. |
| Pipeline derivatives | — | — | Create independent pipelines; derivatives are only a driver hint. |
| Rasterizer discard | Stream output with no rasterized stream | — | Not in RI; a pipeline without a pixel shader in a section without attachments still rasterizes. |
| Primitive restart | Strip cut value | — | Off on both backends: `0xFFFF`/`0xFFFFFFFF` is an ordinary index. Use lists, or one draw per strip. |
| `minSampleShading` (sample-rate shading) | Sample-frequency pixel shader | — | Declared in HLSL: reading `SV_SampleIndex`, or an input with `sample` interpolation, runs the pixel shader per sample on both backends. No fraction between 0 and 1. |
| Pipeline cache | Pipeline library | — | Not in RI. |
| `vkCmdBindPipeline` | `SetPipelineState` + root signature | [`cmdSetPipeline`](../reference/cmdSetPipeline.md) | |

## Commands and synchronization

| Vulkan | D3D12 | RI | How RI maps it |
|---|---|---|---|
| `VkCommandPool` + `VkCommandBuffer` | Allocator + command list | [`RI::CommandList`](../reference/commandList.md) | Each `CommandList` owns its own pool; record, submit once, and reset after its timeline point is reached ([P56](../design-notes/decisions.md#p56)). |
| Secondary command buffers | Bundles | — | Not in RI. |
| `vkQueueSubmit2` | `ExecuteCommandLists` + `Signal` | [`submit`](../reference/submit.md) | Returns a [timeline point](timeline.md). |
| Timeline semaphore | Fence | `RI::TimelinePoint`, `wait`, `isReached` | One timeline per queue ([P20](../design-notes/decisions.md#p20)). |
| Binary semaphores | — | — | Hidden inside swapchains. |
| `VkEvent` | — | — | Not in RI. |
| `vkCmdPipelineBarrier2` (memory barrier) | Global barrier | [`cmdBarrier(cmd, before, after)`](../reference/cmdBarrier.md) | Stage masks only: you name what must finish and what waits ([barriers](barriers.md)). |
| Image layouts, layout transitions | Resource states, layouts | — | Never visible: textures rest in one layout; RI switches around its own operations ([layouts](layouts.md), [P16](../design-notes/decisions.md#p16)). |
| `VK_IMAGE_LAYOUT_UNDEFINED` to drop contents | `DISCARD` barrier, `DiscardResource` | [`cmdDiscard`](../reference/cmdDiscard.md) | Required when a texture takes over memory ([P69](../design-notes/decisions.md#p69)). |

## Rendering

| Vulkan | D3D12 | RI | How RI maps it |
|---|---|---|---|
| `vkCmdBeginRendering` | `OMSetRenderTargets` | [`cmdBeginRendering`](../reference/cmdBeginRendering.md) / `cmdEndRendering` | A **rendering section** with load and store operations ([rendering](rendering.md)). |
| Render pass, subpasses, framebuffer | Render pass (`BeginRenderPass`) | — | Not in RI: rendering sections only. |
| Input attachments (`subpassLoad`) | — | — | Two sections: end the one that writes the target, `cmdBarrier(cmd, Stage::eRenderTarget, Stage::ePixel)`, then read it with `Texture2D.Load(int3(SV_Position.xy, 0))` in the next. |
| `vkCmdClearAttachments` (clear inside a pass) | `ClearRenderTargetView` inside a pass | — | Clears are not allowed inside a section: clear with `LoadOp::eClear` when the section begins, or draw a full-screen triangle. |
| Transient attachments, lazily allocated memory | — | — | Not in RI: attachments are ordinary textures in `eGPU` memory. |
| `loadOp` / `storeOp` | Beginning / ending access | `LoadOp`, `StoreOp` | |
| Resolve attachments | `ResolveSubresource(Region)` | `resolveTo` on an attachment, [`cmdResolve`](../reference/resolve.md) | Color averages; depth and stencil use the modes the GPU reports ([P76](../design-notes/decisions.md#p76)). |
| `vkCmdDraw`, `vkCmdDrawIndexed` | `DrawInstanced`, `DrawIndexedInstanced` | [`cmdDraw`, `cmdDrawIndexed`](../reference/cmdDraw.md) | |
| `vkCmdDrawMeshTasksEXT` | `DispatchMesh` | `cmdDrawMesh` | |
| `vkCmdDispatch` | `Dispatch` | [`cmdDispatch`](../reference/cmdDispatch.md) | |
| `vkCmdClearColorImage`, `vkCmdFillBuffer` | `Clear*View` | [`cmdClearTexture`, `cmdClearBuffer`](../reference/cmdClear.md) | No heap slot needed ([P65](../design-notes/decisions.md#p65)). |
| Clip space y-down (Vulkan) | Clip space y-up | — | Clip space is y-up on both: RI flips Vulkan's viewport. |

## Copies, queries, indirect

| Vulkan | D3D12 | RI | How RI maps it |
|---|---|---|---|
| `vkCmdCopyBuffer` | `CopyBufferRegion` | [`cmdCopyBuffer`](../reference/cmdCopyBuffer.md) | |
| `vkCmdCopyBufferToImage` / `ImageToBuffer` | `CopyTextureRegion` (footprint) | [`cmdCopyBufferToTexture`, `cmdCopyTextureToBuffer`](../reference/copies.md), `copyLayout` | `copyLayout` gives the row pitch both backends accept. |
| `vkCmdCopyImage` | `CopyTextureRegion` | `cmdCopyTexture` | |
| Linear tiling, `vkGetImageSubresourceLayout` | Placed footprints | [`copyLayout`](../reference/copies.md) | Textures are never linear: copy into a buffer in `eReadback` memory (rows `copyLayout(...).rowPitch` apart) and read that. |
| `VkQueryPool` | `ID3D12QueryHeap` | [`RI::QueryPool`](../reference/queryPool.md) | Timestamps, occlusion, pipeline statistics, and mesh statistics or primitives. |
| `vkCmdWriteTimestamp2` | `EndQuery(TIMESTAMP)` | [`cmdWriteTimestamp`](../reference/timestamps.md) | |
| `vkCmdCopyQueryPoolResults` | `ResolveQueryData` | `cmdResolveQueries` | Into a buffer you own. |
| `vkGetQueryPoolResults` | — | — | Results reach the CPU only through `cmdResolveQueries` into a buffer ([queries](../reference/queries.md)). |
| `vkCmdDraw*Indirect(Count)` | `ExecuteIndirect` | [`cmdExecuteIndirect`](../reference/indirect.md) | Level 1. |
| `VK_EXT_device_generated_commands` | `ExecuteIndirect` with root constants | `cmdExecuteIndirectWithRootData` | Level 2: root data per indirect command; you supply the scratch buffer (`indirectScratchRequirements`). |

## Ray tracing and work graphs

| Vulkan | D3D12 | RI | How RI maps it |
|---|---|---|---|
| `VkAccelerationStructureKHR` | Acceleration structure in a buffer | [`RI::AccelerationStructure`](../reference/raytracing.md) | Placed in your memory. |
| `vkCmdBuildAccelerationStructuresKHR` | `BuildRaytracingAccelerationStructure` | `cmdBuildBlas`, `cmdBuildTlas` | Supports in-place updates; you supply the scratch buffer. |
| Ray query (`VK_KHR_ray_query`) | Inline ray tracing (tier 1.1) | `RayQuery` in any shader | Inline only ([P49](../design-notes/decisions.md#p49)). |
| Ray tracing pipelines, SBT | State objects, shader tables | — | Not in v1. |
| (`VK_AMDX_shader_enqueue`) | Work graphs | [`RI::WorkGraph`](../reference/workgraphs.md) | D3D12 only ([P50](../design-notes/decisions.md#p50)). |

## Presentation and debugging

| Vulkan | D3D12 | RI | How RI maps it |
|---|---|---|---|
| `VkSurfaceKHR` | `HWND` | [`RI::Window`](../reference/Window.md) | OS handles; RI creates no window ([P43](../design-notes/decisions.md#p43)). |
| `VkSwapchainKHR` | `IDXGISwapChain` | [`RI::Swapchain`](../reference/swapchain.md) | |
| `vkAcquireNextImageKHR` | `GetCurrentBackBufferIndex` | `acquire` | Returns the screen texture, ready to render. |
| `vkQueuePresentKHR` | `Present` | `present` | |
| `vkSetDebugUtilsObjectNameEXT` | `SetName` | [`setName`](../reference/debugging.md) | |
| Debug labels | PIX events | `cmdBeginMarker`, `cmdEndMarker` | |
| Insert labels, label colours, queue labels | `SetMarker`, colours | — | Not in RI: regions (`cmdBeginMarker`/`cmdEndMarker`) with a name only; use native access for the rest. |
| Device fault | DRED | — | Printed when the device is lost (validation builds) ([P53](../design-notes/decisions.md#p53)). |
| Any native handle | Any native object | `RI::Vk::native(...)`, `RI::D3D12::native(...)` | Through the backend's `Native.hpp` ([native access](../native/index.md)). |

## Not in RI v1

What a Vulkan or D3D12 program may use that RI v1 does not offer. "Native" means a
[native pipeline](../native/import.md) (`importPipeline`) or a
[native section](../native/sections.md), written once per backend.

| Vulkan | D3D12 | Instead |
|---|---|---|
| Compressed formats (BC, ETC2, ASTC) | BC formats | Uncompressed formats ([`Format`](../reference/texture.md)); decompress when loading. |
| Line width, point size | — (1 pixel only) | Quads: one per point or line segment. |
| Alpha to coverage, sample mask, conservative rasterization, shading rate | The same | Native. |
| `vkCmdBlitImage`, mip generation | — | A compute or pixel shader that downsamples: for mip `m`, read a one-mip view of mip `m - 1` with a linear clamp sampler (`SampleLevel` at the destination texel's centre equals a linear blit; a 2×2 box at half size), write a one-mip view of mip `m`, and `cmdBarrier(cmd, Stage::eCompute, Stage::eCompute)` between mips. [`cmdCopyTexture`](../reference/copies.md) copies at the same size only. |
| Specialization constants | — | Root data, or `#define`s with the [shader compiler helper](../helpers/shader-compiler.md). |
| Multiview, viewport arrays | View instancing, viewport arrays | One viewport per draw: [`cmdSetViewport`](../reference/cmdSetViewport.md) between draws, or one section per view. |
| Recording on several threads | Recording on several threads | One device thread records and submits in v1 ([threads](threads.md), [timeline](timeline.md), [P56](../design-notes/decisions.md#p56)). |
| Compute and transfer queues | Compute and copy queues | The graphics queue only ([P37](../design-notes/decisions.md#p37)). |
| Conditional rendering | Predication (`SetPredication`) | A compute pass that writes indirect records (instance count 0 to skip a draw), then [`cmdExecuteIndirect`](../reference/indirect.md). |
| Ray tracing pipelines | State objects | Inline ray queries ([P49](../design-notes/decisions.md#p49)). |
