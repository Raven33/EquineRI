---
symbols: [RI::createComputePipeline, RI::destroyPipeline, RI::Pipeline, RI::ComputePipelineDesc, RI::Bytecode]
---

# RI::createComputePipeline, RI::destroyPipeline

## What it does

A **pipeline** is a shader compiled by the driver for the device's GPU, paired with the
resource layout it needs to run. `RI::createComputePipeline(device, desc)` takes the compute
shader's **bytecode** (SPIR-V on Vulkan, DXIL on D3D12; see
[Compiling shaders](../concepts/shaders.md)) and returns a ready `RI::Pipeline`
([P38](../design-notes/decisions.md#p38)). Graphics pipelines are created with
[`createGraphicsPipeline`](graphicsPipeline.md) and destroyed with the same `destroyPipeline`.

Step by step:

1. RI **reads the shader**: on Vulkan it checks that the entry point is `main` and that the
   stage is compute; on both backends it checks that resources are accessed through the
   descriptor heap rather than declared at explicit registers or bindings, and reads the size of
   the shader's [root data](../concepts/root-data.md) ([P45](../design-notes/decisions.md#p45),
   [P67](../design-notes/decisions.md#p67)).
2. RI **builds the layout** from that information: on Vulkan, a `VkPipelineLayout` with the
   device's resource and sampler descriptor set layouts plus a push-constant range for the root
   data; on D3D12, an `ID3D12RootSignature` with root constants at `b0, space999` and direct
   heap-indexing flags. You never write a pipeline layout or a root signature yourself.
3. The driver **compiles** the pipeline during this call. Compiling a pipeline can take
   milliseconds, so create pipelines up front or on a loading thread rather than while recording
   commands ([P38](../design-notes/decisions.md#p38)).

`pipeline.rootDataSize` holds the root data size read from the shader, in bytes (0 if it
declares none).

## Signature

--8<-- "generated/signatures/RI.createComputePipeline.md"

--8<-- "generated/signatures/RI.destroyPipeline.md"

--8<-- "generated/signatures/RI.Pipeline.md"

--8<-- "generated/signatures/RI.ComputePipelineDesc.md"

--8<-- "generated/signatures/RI.Bytecode.md"

## Example

```cpp
--8<-- "snippets/ri/compute.cpp:load-shader"
```

```cpp
--8<-- "snippets/ri/compute.cpp:create-pipeline"
```

The bytecode is only read during the call; you may free it afterwards.

## The same in native code

=== "RI"

    ```cpp
    --8<-- "snippets/ri/compute.cpp:create-pipeline"
    ```

=== "Vulkan"

    ```cpp
    --8<-- "snippets/vulkan/compute.cpp:create-pipeline"
    ```

    What to watch for: the pipeline layout must match the shader's descriptor sets and
    push-constant range. RI checks the bindings and reads the root data size from the SPIR-V
    using SPIRV-Reflect. The `VkShaderModule` can be destroyed as soon as
    `vkCreateComputePipelines` returns.

=== "D3D12"

    ```cpp
    --8<-- "snippets/d3d12/compute.cpp:create-pipeline"
    ```

    What to watch for: bindless shaders require a root signature with the
    `D3D12_ROOT_SIGNATURE_FLAG_CBV_SRV_UAV_HEAP_DIRECTLY_INDEXED` and
    `D3D12_ROOT_SIGNATURE_FLAG_SAMPLER_HEAP_DIRECTLY_INDEXED` flags. RI finds the root data (at
    `b0, space999`) with its own DXIL reader, which works even on stripped shaders.

## Rules and errors

**Programmer errors**, in every build, with a readable message:

- the bytecode is empty, or is not valid SPIR-V (Vulkan) or DXIL (D3D12);
- Vulkan: the shader has no entry point named `main`, or is not a compute shader (on D3D12, a
  non-compute shader fails in `CreateComputePipelineState`);
- the shader declares more than one root data block;
- the shader declares a resource at a register or binding (`declared resources are not supported
  yet; reach resources through ResourceDescriptorHeap[]`,
  [P30](../design-notes/decisions.md#p30));
- Vulkan: `SamplerDescriptorHeap` is at set 0, binding 1 (DXC's default) instead of set 1,
  binding 0; compile the shader with `-fvk-bind-sampler-heap 0 1` (binding 0, set 1).

**Unsupported** error, in every build: the shader's root data is larger than
`device.limits.maxRootDataSize` ([P44](../design-notes/decisions.md#p44)).

Destroy a pipeline only after all GPU work that uses it has finished. `destroyPipeline`
releases the native pipeline (unless it was imported) and resets the `RI::Pipeline` struct.

## Related decisions

- [P38](../design-notes/decisions.md#p38): complete state up front; compiled at creation.
- [P23](../design-notes/decisions.md#p23), [P54](../design-notes/decisions.md#p54): the layout
  comes from the shader.
- [P44](../design-notes/decisions.md#p44), [P45](../design-notes/decisions.md#p45): root data
  size from the shader.
- [P67](../design-notes/decisions.md#p67): RI's own DXIL reader.
- [P29](../design-notes/decisions.md#p29): bytecode only.
