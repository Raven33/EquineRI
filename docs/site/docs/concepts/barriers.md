# Barriers

## Why the GPU needs them

The GPU does not run a command list one command at a time. It overlaps commands whenever it
can, and it keeps writes in caches that other parts of the GPU may not see. When one command
**writes** memory and a later command **reads** or **writes** the same memory, you must tell
the GPU to wait for the write to finish and make it visible, or the later command may see stale
data. That synchronization command is a **barrier**.

In RI, barriers are **explicit**: you write them ([P36](../design-notes/decisions.md#p36)).
RI does not track which buffers or textures a command uses: with bindless access, a dispatch or
draw call does not reveal which resources its shader reads or writes, so RI cannot know for
certain, and it does not guess.

## Coarse barriers: stage to stage

An RI barrier names two sets of **stages**, not resources
([P94](../design-notes/decisions.md#p94)):

```cpp
--8<-- "snippets/ri/compute.cpp:barrier-copy-compute"
```

`cmdBarrier(cmd, before, after)` means: **every write** made by the `before` stages, in
commands recorded earlier, is finished and visible to **every access** by the `after` stages,
in commands recorded later.

| Stage | Covers |
|---|---|
| `Stage::eCopy` | copy commands (`cmdCopyBuffer`, `cmdCopyTexture`, `cmdCopyBufferToTexture`, `cmdCopyTextureToBuffer`), small writes (`cmdWriteSmallData`), and clears (`cmdClearTexture`, `cmdClearBuffer`) |
| `Stage::eCompute` | compute shaders (`cmdDispatch`) |
| `Stage::eIndirect` | reading indirect arguments ([`cmdExecuteIndirect`](../reference/indirect.md)) |
| `Stage::eVertex` | every shader stage before rasterization (vertex, hull, domain, geometry, task, and mesh shaders), including the buffers they pull vertices from, and index-buffer reads |
| `Stage::ePixel` | pixel shaders |
| `Stage::eRenderTarget` | color attachment reads and writes in a rendering section, and color resolves |
| `Stage::eDepthStencil` | depth and stencil tests and writes in a rendering section, and depth/stencil resolves |
| `Stage::eAccelerationStructure` | acceleration structure builds and updates (requires `DeviceLimits::rayTracing`) |
| `Stage::eAll` | every stage |

Stages combine with `|`.

A barrier is needed **between a write and a later access** (read or write) of the same memory:

- copy, then a shader reads the copied data: `cmdBarrier(cmd, Stage::eCopy, Stage::eCompute)`;
- a shader writes, then a copy reads: `cmdBarrier(cmd, Stage::eCompute, Stage::eCopy)`;
- a shader writes, then another dispatch reads: `cmdBarrier(cmd, Stage::eCompute, Stage::eCompute)`;
- a rendering section writes a texture, then shaders sample it:
  `cmdBarrier(cmd, Stage::eRenderTarget | Stage::eDepthStencil, Stage::ePixel | Stage::eCompute)`;
- a compute shader writes a buffer, then a draw pulls vertices from it:
  `cmdBarrier(cmd, Stage::eCompute, Stage::eVertex)`.

The `before` side covers everything recorded earlier, **including earlier submissions**: a
command list that reads what a previous submission wrote starts with a barrier too.

A **read followed by a write** of the same memory needs one too (write-after-read): the write
must not start before the read has finished. Write it with the reading stages as `before`: a
texture sampled by pixel shaders in one frame and written by a compute shader in the next takes
`cmdBarrier(cmd, Stage::ePixel, Stage::eCompute)` before the write.

Two reads never need a barrier. Two dispatches that write different buffers and read nothing
of each other need none either.

## Why coarse is enough

Naming resources in a barrier ("only this buffer") is the fine-grained form. RI has **no
resource-naming barrier** ([P72](../design-notes/decisions.md#p72)): on desktop GPUs, a
barrier that changes no image layout costs about the same whether it names one resource or
none. Buffers have no layouts, so for them a global barrier is all there is. Textures have layouts,
but RI keeps every texture in one resting layout between operations, so barriers between your
work never change one ([Image layouts are RI's business](layouts.md)). Finer control is
available through native code.

## Attachments

Rendering sections are RI's own operations. Around them RI switches textures between layouts,
and its switch back to rest at `cmdEndRendering` already makes the section's attachment writes
visible on backends that switch. Write the barrier after a section anyway: on Vulkan with
unified layouts (or `eGeneral` mode) there is no switch, and the barrier is what orders the
next reads. On D3D12, global barriers cannot name attachment accesses, so `Stage::eRenderTarget`
and `Stage::eDepthStencil` add nothing there, and a barrier whose `before` or `after` holds only
attachment stages records nothing.

The same goes **before** a section that writes an attachment earlier work wrote or read: a
depth texture cleared and written by every frame, or a target sampled in one frame and rendered
to in the next. With frames in flight, the previous frame's commands may still run while the
next frame's section starts. Where RI switches layouts, its switch into the section waits for
all earlier work on the GPU, so the barrier adds nothing; on Vulkan with unified layouts
there is no switch, and the barrier is what orders them. One barrier at the start of the frame
covers every attachment the frame rewrites:
`cmdBarrier(cmd, Stage::ePixel | Stage::eRenderTarget | Stage::eDepthStencil, Stage::eRenderTarget | Stage::eDepthStencil)`.

## The CPU side: nothing to do

On D3D12, once a submission's fence value is reached, the CPU sees its writes in mapped
memory. Vulkan needs one more barrier, from all GPU writes to the **host** stage, before the
CPU can read them. RI's [`cmdEnd`](../reference/cmdBegin.md) adds this barrier on Vulkan, so on
both backends: **once the submission's `TimelinePoint` is reached, mapped memory holds the GPU's
results**. You never write a barrier to the CPU.

## The same in native code

=== "RI"

    ```cpp
    --8<-- "snippets/ri/compute.cpp:record"
    ```

=== "Vulkan"

    A global memory barrier (`VkMemoryBarrier2`) through `vkCmdPipelineBarrier2`:

    ```cpp
    --8<-- "snippets/vulkan/compute.cpp:barrier-function"
    ```

    ```cpp
    --8<-- "snippets/vulkan/compute.cpp:record"
    ```

    | RI stage | Vulkan stage |
    |---|---|
    | `eCopy` | `VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT` |
    | `eCompute` | `VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT` |
    | `eIndirect` | `VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT` (plus `VK_PIPELINE_STAGE_2_COMMAND_PREPROCESS_BIT_EXT` when `DeviceLimits::indirectRootData` is `true`) |
    | `eVertex` | `VK_PIPELINE_STAGE_2_INDEX_INPUT_BIT \| VK_PIPELINE_STAGE_2_PRE_RASTERIZATION_SHADERS_BIT` |
    | `ePixel` | `VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT` |
    | `eRenderTarget` | `VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT` |
    | `eDepthStencil` | `VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT \| VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT` |
    | `eAccelerationStructure` | `VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR` |
    | `eAll` | `VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT` |

    RI uses `VK_ACCESS_2_MEMORY_WRITE_BIT` as the source access and
    `VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT` as the destination access.

=== "D3D12"

    A global enhanced barrier (`D3D12_GLOBAL_BARRIER`) through `ID3D12GraphicsCommandList7::Barrier`:

    ```cpp
    --8<-- "snippets/d3d12/compute.cpp:barrier-function"
    ```

    ```cpp
    --8<-- "snippets/d3d12/compute.cpp:record"
    ```

    | RI stage | D3D12 sync | Accesses |
    |---|---|---|
    | `eCopy` | `SYNC_COPY \| SYNC_CLEAR_UNORDERED_ACCESS_VIEW` | `COPY_SOURCE \| COPY_DEST \| UNORDERED_ACCESS` |
    | `eCompute` | `SYNC_COMPUTE_SHADING` | `UNORDERED_ACCESS \| SHADER_RESOURCE \| CONSTANT_BUFFER` (plus `RAYTRACING_ACCELERATION_STRUCTURE_READ` when `DeviceLimits::rayTracing` is supported) |
    | `eIndirect` | `SYNC_EXECUTE_INDIRECT` | `INDIRECT_ARGUMENT` |
    | `eVertex` | `SYNC_INDEX_INPUT \| SYNC_VERTEX_SHADING` | `INDEX_BUFFER \| UNORDERED_ACCESS \| SHADER_RESOURCE \| CONSTANT_BUFFER` (plus `RAYTRACING_ACCELERATION_STRUCTURE_READ` when `DeviceLimits::rayTracing` is supported) |
    | `ePixel` | `SYNC_PIXEL_SHADING` | `UNORDERED_ACCESS \| SHADER_RESOURCE \| CONSTANT_BUFFER` (plus `RAYTRACING_ACCELERATION_STRUCTURE_READ` when `DeviceLimits::rayTracing` is supported) |
    | `eRenderTarget`, `eDepthStencil` | none: covered by RI's switch at `cmdEndRendering` | none |
    | `eAccelerationStructure` | `SYNC_BUILD_RAYTRACING_ACCELERATION_STRUCTURE` | `RAYTRACING_ACCELERATION_STRUCTURE_READ \| RAYTRACING_ACCELERATION_STRUCTURE_WRITE` |
    | `eAll` | `SYNC_ALL` | every access above |

    What to watch for: enhanced barriers need the Agility SDK and a recent driver; the older
    `ResourceBarrier` with resource states is the legacy model.

## Related decisions

- [P36](../design-notes/decisions.md#p36): explicit barriers, coarse stage to stage by
  default; the inference rule.
- [P72](../design-notes/decisions.md#p72): no resource-naming barrier.
- [P10](../design-notes/decisions.md#p10): coarse is the default form of synchronization.
- [P94](../design-notes/decisions.md#p94): the stages; the host barrier in `cmdEnd` on Vulkan.
