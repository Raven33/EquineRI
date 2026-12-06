---
symbols: [RI::createGraphicsPipeline, RI::GraphicsPipelineDesc, RI::DepthState, RI::CompareOp, RI::CullMode, RI::Topology, RI::FillMode, RI::DepthBias, RI::StencilState, RI::StencilFace, RI::StencilOp, RI::BlendState, RI::BlendFactor, RI::BlendOp, RI::ColorMask]
---

# RI::createGraphicsPipeline

## What it does

`RI::createGraphicsPipeline(device, desc)` compiles the shaders and **all** fixed-function state into a single pipeline object up front ([P38](../design-notes/decisions.md#p38)). RI never compiles a pipeline later while recording commands: what you create is what runs. Set the pipeline with [`cmdSetPipeline`](cmdSetPipeline.md) inside a [rendering section](../concepts/rendering.md), and destroy it with [`destroyPipeline`](pipeline.md).

`GraphicsPipelineDesc` fields:

- `vertex`, `pixel`: shader bytecode (SPIR-V on Vulkan, DXIL on D3D12) with entry point `main`. Leave `pixel` empty for a depth-only pipeline. The shader fields are `Bytecode` (a `std::span`): they point at bytes you own, which must stay alive until `createGraphicsPipeline` returns. A temporary in the designated initializer lives long enough; `desc.vertex = loadShader(...)` on a separate line leaves a dangling span.
- `hull`, `domain`: **tessellation** shaders ([P102](../design-notes/decisions.md#p102)), compiled with profiles `hs_6_6` and `ds_6_6` (Vulkan calls them tessellation control and evaluation shaders). Provide both or neither. When provided, set `topology` to `Topology::ePatchList` and `patchControlPoints` between 1 and 32; the GPU must also report `DeviceLimits::tessellation`.
- `geometry`: a **geometry shader** (`gs_6_6`), which runs after the vertex shader (or after the domain shader when tessellation is active). The GPU must report `DeviceLimits::geometryShaders`. Geometry shaders are slow on AMD and NVIDIA, so mesh or compute shaders usually do the same work faster; they remain useful for ports and for layered rendering, such as drawing all six faces of a [cube texture](texture.md#shapes) in one draw using `SV_RenderTargetArrayIndex`.
- `task`, `mesh`: a **mesh pipeline** provides a mesh shader (`ms_6_6`) instead of `vertex`, and optionally a task (amplification) shader (`as_6_6`) before it. Draw with [`cmdDrawMesh`](cmdDraw.md); `topology` is ignored because the mesh shader declares its own output topology. The GPU must report `DeviceLimits::meshShaders`.
- `colorFormats`, `depthFormat`, `samples`: the attachment formats and sample count the pipeline renders to. They must match the rendering section where the pipeline is used.
- `topology`: `eTriangleList` (default), `eTriangleStrip`, `eLineList`, `eLineStrip`, `ePointList`, or `ePatchList` (for tessellation). Points are one pixel and lines are one pixel wide on both backends because D3D12 has no point size or line width; draw quads for larger points (sprites) or thick lines.
- `fill`: `eSolid` (default) or `eWireframe`, which draws triangle edges as lines. Culling still applies to the triangle: with `cull = CullMode::eBack`, only the edges of front-facing triangles are drawn (test `texture.wireframe_culls_back_faces`).
- `cull`: `eNone` (default), `eFront`, or `eBack`. `frontCounterClockwise` selects which triangle winding faces the camera (clockwise by default on both backends). Winding is judged as the triangle appears on screen, which is clip space with y up ([Rendering](../concepts/rendering.md#clip-space-points-up-on-both-backends)); in pixel coordinates, where y goes down, it is the opposite.
- `depth`: `test` enables comparing against the depth attachment, `write` stores the new depth, and `compare` sets the comparison operator (`CompareOp::eLess` by default).
- `depthBias`: added to each fragment's depth before the depth test to reduce shadow acne. It computes `constant * r + slope * (triangle depth slope)`, clamped in magnitude to `clamp` (`0` means no limit), where `r` is the smallest representable depth step of the format. `constant` is an integer because D3D12 takes an integer. Like all pipeline state, depth bias is fixed: two different biases require two pipelines.
- `depthClamp`: clamps fragment depth to `0..1` instead of clipping triangles beyond the near and far planes, which is useful for shadow maps when objects sit behind the light's near plane.
- `stencil`: `test` enables the stencil test, with one `readMask` and one `writeMask` shared by both faces (matching D3D12), a `reference` value, and per-face (`front`, `back`) operations (`fail`, `depthFail`, `pass`) and `compare` function. The pipeline's `reference` is the default: [`cmdSetStencilReference`](cmdSetViewport.md) overrides it inside a rendering section so one pipeline can tag different objects with different values ([P104](../design-notes/decisions.md#p104)). The stencil test also runs with the depth test off (`depth.test = false`): the depth test then counts as passed, so `depthFail` never applies.
- `blend`: either empty (every color target is written as is) or one `BlendState` per entry in `colorFormats`. Each `BlendState` configures `enable`, separate color and alpha factors and operations (`result = src * srcFactor (op) dst * dstFactor`; `BlendOp::eMin` and `BlendOp::eMax` ignore the factors), and a `ColorMask` (`writeMask`) of channels to write.

There is **no vertex input** ([P39](../design-notes/decisions.md#p39)): vertex shaders pull their data from buffers using `SV_VertexID` (indexed draws pass the index as `SV_VertexID`, see [`cmdDrawIndexed`](cmdDraw.md)).

Classic stages run in the order `vertex` → `hull` → `domain` → `geometry` → `pixel` (mesh pipelines run `task` → `mesh` → `pixel`). Every stage sees the same `EQ_ROOT_DATA` block, and `pipeline.rootDataSize` reports its size in bytes ([P44](../design-notes/decisions.md#p44)).

## Signature

--8<-- "generated/signatures/RI.createGraphicsPipeline.md"

--8<-- "generated/signatures/RI.GraphicsPipelineDesc.md"

--8<-- "generated/signatures/RI.DepthState.md"

--8<-- "generated/signatures/RI.CompareOp.md"

--8<-- "generated/signatures/RI.CullMode.md"

--8<-- "generated/signatures/RI.Topology.md"

--8<-- "generated/signatures/RI.FillMode.md"

--8<-- "generated/signatures/RI.DepthBias.md"

--8<-- "generated/signatures/RI.StencilState.md"

--8<-- "generated/signatures/RI.StencilFace.md"

--8<-- "generated/signatures/RI.BlendState.md"

## Example

```cpp
--8<-- "snippets/ri/textures.cpp:create-pipeline"
```

A depth-only pipeline (a depth prepass, a shadow map):

```cpp
--8<-- "snippets/ri/textures.cpp:create-pipeline-depth-only"
```

The shaders:

```hlsl
--8<-- "snippets/hlsl/doc_triangle_vs.hlsl:main"
```

```hlsl
--8<-- "snippets/hlsl/doc_triangle_ps.hlsl:main"
```

## The same in native code

=== "RI"

    ```cpp
    --8<-- "snippets/ri/textures.cpp:create-pipeline"
    ```

=== "Vulkan"

    ```cpp
    --8<-- "snippets/vulkan/textures.cpp:create-pipeline"
    ```

    What to watch for: with dynamic rendering, `VkPipelineRenderingCreateInfo` gives the
    attachment formats instead of a render pass. Viewport and scissor are dynamic state, so
    one pipeline fits any target size. The pipeline layout must match the descriptor sets
    and push constants the shaders use.

=== "D3D12"

    ```cpp
    --8<-- "snippets/d3d12/textures.cpp:create-pipeline"
    ```

    What to watch for: the root signature is part of the pipeline; RI builds it from the DXIL
    ([P67](../design-notes/decisions.md#p67)). `PrimitiveTopologyType` is only the family
    (triangle, line, point, patch): the exact topology, with the number of control points of
    a patch, is set when drawing. Every member left at zero
    must still be valid (`SampleMask`, the blend description).

## Rules and errors

- Every stage that declares root data must declare the same size: a mismatch is a **programmer error**. A stage that declares root data but never reads it counts as declaring none ([root data](../concepts/root-data.md#one-c-struct-for-both-backends)). Root data larger than `device.limits.maxRootDataSize` is **unsupported**.
- More than 8 `colorFormats` is a **programmer error** on D3D12.
- Every value the pixel shader reads must be written by the stage before it (`geometry`, `domain`, `vertex`, or `mesh`) in the same slot: pass them in one struct ([values passed to the pixel shader](../concepts/shaders.md#values-passed-to-the-pixel-shader), [P101](../design-notes/decisions.md#p101); **programmer error** in validation builds).
- Shader bytecode that is not valid SPIR-V on Vulkan (or DXIL on D3D12) is a **programmer error**.
- When `depth.write` is `true` and `depth.test` is `false`, RI enables the depth test with `CompareOp::eAlways` on both backends so that depth is written unconditionally.
- Binding a pipeline with `depth.write` set inside a read-only depth section is a **programmer error** in validation builds.
- Provide either `vertex` or `mesh`, not both, and provide `task` only when `mesh` is provided (**programmer error**). Creating a mesh pipeline on a GPU without `DeviceLimits::meshShaders` is **unsupported**.
- Provide `hull` and `domain` together, with `Topology::ePatchList` and `patchControlPoints` from 1 to 32; use `Topology::ePatchList` only with `hull` and `domain`; and do not pass `hull`, `domain`, or `geometry` in a mesh pipeline (**programmer error** in validation builds). Using geometry or tessellation shaders on a GPU without `DeviceLimits::geometryShaders` or `DeviceLimits::tessellation` is **unsupported**.
- `blend` must be either empty or have one entry per element in `colorFormats`, and enabling `stencil.test` requires a `depthFormat` that includes stencil (**programmer error** in validation builds).
- Alpha blend factors that name a color (`BlendFactor::eSrcColor`, `eOneMinusSrcColor`, `eDstColor`, `eOneMinusDstColor`) are mapped to the matching alpha factor on D3D12, as D3D12 requires.
- `samples` must be supported for every attachment format ([`formatSupported`](formatSupported.md)).

## Related decisions

- [P38](../design-notes/decisions.md#p38): complete state up front, compiled at creation.
- [P39](../design-notes/decisions.md#p39): vertex pulling, no input layouts.
- [P44](../design-notes/decisions.md#p44), [P45](../design-notes/decisions.md#p45): root data
  from the shader.
- [P67](../design-notes/decisions.md#p67): RI builds the D3D12 root signature.
- [P102](../design-notes/decisions.md#p102): geometry and tessellation shaders, line strips,
  wireframe, depth bias and clamp.
