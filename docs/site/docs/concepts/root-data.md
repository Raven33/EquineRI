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

A pipeline has **one** root data block, visible to every stage (Vulkan: one push-constant
range with `VK_SHADER_STAGE_ALL`; D3D12: root constants with `D3D12_SHADER_VISIBILITY_ALL`).
In a graphics or mesh pipeline, a stage may declare it or not: a vertex shader alone may read
it while the pixel shader declares none. The stages that declare it must declare the same
size, or pipeline creation reports a programmer error.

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

RI's compile rule passes `-fvk-use-dx-layout` to DXC when compiling to SPIR-V, so constant
buffers (`ConstantBuffer<T>` read from the heap) use D3D12's layout on both backends
([P54](../design-notes/decisions.md#p54), [P93](../design-notes/decisions.md#p93)).
**Root data is the exception:** on Vulkan it is a push-constant block, and DXC does not apply
D3D12's layout to push constants. It packs them tightly instead:

| `struct Root { uint a, b, c; float2 d; float3 e; float f; float v[4]; }` | Vulkan (push constants) | D3D12 (root constants) |
|---|---|---|
| `float2 d` | offset 12 | offset 16 (a vector never crosses a 16-byte row) |
| `float3 e` | offset 20 | offset 32 |
| `float f` | offset 32 | offset 44 |
| `float v[4]` | 4-byte elements | each element on a 16-byte row |

So one C++ struct matches both backends only when the two layouts agree, which they do when:

- every member is a 32-bit scalar (`uint`, `int`, `float`), or a vector that starts on a
  16-byte row or fits in the rest of its row (a `float4` at offset 16, a `float2` at offset
  8 or 24, a `float3` at offset 0 or 16), and
- there are no arrays, except arrays of `float4` or `uint4` (16-byte elements in both).

When a vector would cross a row, add the padding **in the HLSL struct and in C++ alike**
(`uint a, b, c, pad; float2 d;`); padding only the C++ side makes the sizes differ on Vulkan.
The [size check](#rules-and-errors) catches a total-size mismatch on the backend you run, but
not members that moved inside a struct of the same size, so a `static_assert(sizeof(MyRoot)
== ...)` next to the C++ struct helps. Constant buffers have no such restriction: they use
D3D12's layout on both backends, arrays included (each element on a 16-byte row).

The size ends at the last member: it is **not** rounded up to 16 bytes. `{ float4 a; float b;
uint c; }` is 24 bytes on both backends, the same as its C++ mirror.

A shader that reads only some members keeps the whole block: the compiler removes members of
an ordinary struct, but not of a constant buffer, so `pipeline.rootDataSize` stays the full
struct's size and pipelines whose shaders read different members of the same struct take the
same C++ value.

If the shader never reads the root data block, the compiler removes it and RI treats the
shader as having **no** root data (`rootDataSize` is 0). Setting root data for such a
pipeline is an error, so call `cmdSetRootData` only for pipelines whose shaders actually
read their root data.

## Rules and errors

- **Size check** (validation builds, [P24](../design-notes/decisions.md#p24)): the size you
  pass must equal the size the shader declares (`pipeline.rootDataSize`). Otherwise:
  `programmer error: root data is 8 bytes, but the pipeline's shader declares 20 bytes`.
  Setting root data for a pipeline whose shader declares none is also an error.
- **Layout check** (validation builds, Vulkan): a root data block whose member offsets or
  array strides differ from D3D12's packing fails pipeline creation with a **programmer
  error** naming the member, for example `root data member 'w' is at byte 4 on Vulkan but 16
  on D3D12`. D3D12 cannot see the difference, so run a validation build on Vulkan once.
  Only SPIR-V that DXC generated is checked: a shader from another front end (GLSL through
  glslang, for instance) never runs on D3D12, so its push-constant layout is its own.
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
