# Root data

## What it is

**Root data** is a small block of values that you pass from C++ directly in the command list
for each dispatch or draw, without creating a buffer—for example, descriptor heap slots, a
scale factor, or an element count. It is the fastest way to pass a few values to a shader.
Natively, it maps to Vulkan's *push constants* and D3D12's *root constants*.

## Declaring it in the shader

Mark the shader's root data once, with the macro `EQ_ROOT_DATA(Type, name)` from
`shaders/equine/root.hlsli` ([P45](../design-notes/decisions.md#p45)):

```hlsl
--8<-- "snippets/hlsl/doc_compute.hlsl:root-data"
```

The macro expands differently for each target:

| Target | `EQ_ROOT_DATA(Root, root)` becomes |
|---|---|
| SPIR-V (Vulkan) | `[[vk::push_constant]] ConstantBuffer<Root> root` |
| DXIL (D3D12) | `ConstantBuffer<Root> root : register(b0, space999)` |

Register space 999 is **reserved** for root data; no other resource in the shader may use
it. RI locates `b0, space999` in the DXIL bytecode (even when reflection is stripped) and
turns it into D3D12 root constants.

You do not write a byte size in C++, add a `[RootSignature]` attribute in HLSL, or declare
root data in the pipeline description: **the shader is the source of truth** for the size and
layout of root data ([P44](../design-notes/decisions.md#p44),
[P54](../design-notes/decisions.md#p54)). A shader may declare at most one root data block.

## Setting it from C++

Write a C++ struct with the same members in the same order:

```cpp
--8<-- "snippets/ri/compute.cpp:root-struct"
```

and set it after binding the pipeline and before dispatching or drawing:

```cpp
--8<-- "snippets/ri/compute.cpp:set-state"
```

`RI::Helpers::cmdSetRootData(cmd, value)` forwards `sizeof(value)` bytes to the core
`RI::cmdSetRootData(cmd, bytes)` (which takes a `std::span<const std::byte>`). At compile
time, the helper enforces that the struct is trivially copyable (and not a pointer or
`std::span`), that its size is a multiple of 4 bytes, and that it does not exceed
`kMaxRootDataSize` ([P107](../design-notes/decisions.md#p107)). The bytes are copied into
the command list immediately, so you can modify or destroy the struct right after the call.

## One C++ struct for both backends

SPIR-V and DXIL lay out constant buffers differently by default. RI's compile rule passes
`-fvk-use-dx-layout` to DXC when compiling to SPIR-V, so **both use D3D12's layout** and one
C++ struct matches both ([P54](../design-notes/decisions.md#p54),
[P93](../design-notes/decisions.md#p93)). With that layout, a struct of 32-bit scalars, as
above, maps one to one. Be careful with vectors: a `float3` followed by a `float` packs into
16 bytes, but a `float3` does not start in the middle of a 16-byte row.

Under D3D12 constant-buffer packing rules, **a vector never crosses a 16-byte boundary.**
For example, a `float2` that would start at byte offset 12 is pushed to offset 16, so
`uint, uint, uint, float2` takes 24 bytes in HLSL but 20 bytes in C++ (if written as five
32-bit fields). Because the C++ compiler does not insert that padding automatically, either
add an explicit padding member in C++ or stick to 32-bit scalars (`uint`, `float`, `int`),
which match one to one. The [size check](#rules-and-errors) in validation builds catches a
total-size mismatch, but it cannot detect fields that are misaligned inside a struct of the
same total size, so adding `static_assert(sizeof(MyRoot) == ...)` next to the C++ struct
helps.

If the shader never reads the root data block, the compiler removes it and RI treats the
shader as having **no** root data (`rootDataSize` is 0). Setting root data for such a
pipeline is an error, so call `cmdSetRootData` only for pipelines whose shaders actually
read their root data.

## Rules and errors

- **Size check** (validation builds, [P24](../design-notes/decisions.md#p24)): the size you
  pass must equal the size the shader declares (`pipeline.rootDataSize`). Otherwise:
  `programmer error: root data is 8 bytes, but the pipeline's shader declares 20 bytes`.
  Setting root data for a pipeline whose shader declares none is also an error.
- **Size limit** ([P44](../design-notes/decisions.md#p44)): a shader may declare up to
  `device.limits.maxRootDataSize` bytes: 256 on D3D12 (64 root constants), and the GPU's
  push-constant limit on Vulkan (at least 128), capped at `kMaxRootDataSize` (256) on
  every backend ([P107](../design-notes/decisions.md#p107)). A shader that declares more than
  `device.limits.maxRootDataSize` bytes fails pipeline or work-graph creation
  (`createComputePipeline`, `createGraphicsPipeline`, or `createWorkGraph`) with an
  **unsupported** error.
- **Set the pipeline first**: `cmdSetRootData` validates the byte count against the currently
  bound pipeline (`pipeline.rootDataSize`) and records the data for that pipeline's type
  (compute, graphics, or work graph).

## The same in native code

=== "RI"

    ```cpp
    --8<-- "snippets/ri/compute.cpp:set-state"
    ```

=== "Vulkan"

    The pipeline layout declares a push-constant range of exactly the root data's size:

    ```cpp
    --8<-- "snippets/vulkan/compute.cpp:create-pipeline"
    ```

    ```cpp
    --8<-- "snippets/vulkan/compute.cpp:root-data"
    ```

=== "D3D12"

    The root signature declares 32-bit root constants at `b0, space999`:

    ```cpp
    --8<-- "snippets/d3d12/compute.cpp:create-pipeline"
    ```

    ```cpp
    --8<-- "snippets/d3d12/compute.cpp:root-data"
    ```

## Related decisions

- [P44](../design-notes/decisions.md#p44): the size is whatever the shader declares; RI picks
  no budget.
- [P45](../design-notes/decisions.md#p45): `EQ_ROOT_DATA` and the reserved register space.
- [P24](../design-notes/decisions.md#p24): the C++ side is checked against the shader in
  validation builds.
- [P54](../design-notes/decisions.md#p54): one layout rule (`-fvk-use-dx-layout`).
- [P94](../design-notes/decisions.md#p94): root data size read from SPIR-V (SPIRV-Reflect) and
  DXIL (RI's own reader).
