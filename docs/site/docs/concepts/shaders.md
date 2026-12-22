# Compiling shaders for RI

## RI takes bytecode

RI does not compile shaders: you give it **bytecode**, SPIR-V on Vulkan and DXIL on D3D12
([P29](../design-notes/decisions.md#p29)). Shaders are written in HLSL and compiled for both
backends with **one compiler**, DXC (DirectX Shader Compiler) ([P4](../design-notes/decisions.md#p4)).
To compile at run time, use the [shader compiler helper](../helpers/shader-compiler.md).

```cpp
--8<-- "snippets/ri/compute.cpp:load-shader"
```

## The compile rule

Shaders for RI must be compiled with these DXC options
([P93](../design-notes/decisions.md#p93)):

| Option | Target | Why |
|---|---|---|
| `-T cs_6_6` (or newer) | both | shader profile (`cs_6_6`, `vs_6_6`, `ps_6_6`, ...): shader model 6.6 or newer, for `ResourceDescriptorHeap[]` (bindless) |
| `-E main` | both | RI's entry point is `main` |
| `-HV 2021` | both | compile as HLSL 2021 |
| `-I <repository>/shaders` | both | finds `equine/root.hlsli` ([root data](root-data.md)) |
| `-spirv -fspv-target-env=vulkan1.3` | SPIR-V | emit Vulkan 1.3 SPIR-V |
| `-fvk-use-dx-layout` | SPIR-V | use D3D12's constant-buffer layout, so one C++ struct fits both backends; root data is the exception ([Root data](root-data.md#one-c-struct-for-both-backends), [P54](../design-notes/decisions.md#p54)) |
| `-fvk-bind-sampler-heap 0 1` | SPIR-V | place `SamplerDescriptorHeap` in set 1, binding 0, where RI's [heap](descriptors.md) binds it ([P94](../design-notes/decisions.md#p94)) |
| `-fvk-support-nonzero-base-vertex` | SPIR-V | make `SV_VertexID` leave out the first vertex and vertex offset, as on D3D12 ([P117](../design-notes/decisions.md#p117)) |
| `-fvk-support-nonzero-base-instance` | SPIR-V | make `SV_InstanceID` leave out the first instance, as on D3D12 ([P117](../design-notes/decisions.md#p117)) |
| `-fvk-stage-io-order=alpha` | SPIR-V | number the values passed between stages by semantic name, not declaration order, so stages link as on D3D12 ([P101](../design-notes/decisions.md#p101)) |
| `-fspv-enable-maximal-reconvergence` | SPIR-V | make lanes rejoin after a branch or a loop where the source shows it, which wave operations and group barriers there rely on; RI drops the request on a GPU without `VK_KHR_shader_maximal_reconvergence` ([P127](../design-notes/decisions.md#p127)) |

Nothing is needed for DXIL beyond the common options. RI reads what it needs from DXIL with
its own reader, even with reflection and debug information stripped
(`-Qstrip_reflect -Qstrip_debug`) ([P67](../design-notes/decisions.md#p67)).

By hand:

```text
dxc -T cs_6_6 -E main -HV 2021 -I shaders -spirv -fspv-target-env=vulkan1.3 \
    -fvk-use-dx-layout -fvk-bind-sampler-heap 0 1 -fvk-support-nonzero-base-vertex \
    -fvk-support-nonzero-base-instance -fvk-stage-io-order=alpha \
    -fspv-enable-maximal-reconvergence \
    -Fo my_shader.spv my_shader.hlsl
dxc -T cs_6_6 -E main -HV 2021 -I shaders -Fo my_shader.dxil my_shader.hlsl
```

## In CMake

The build downloads one pinned DXC release (verified by SHA-256) at configure time. That release
includes the DXIL signer (`dxil.dll` / `libdxil.so`), so DXIL compiled on Linux loads on D3D12
on Windows. `equine_add_shaders` compiles each file to both `.spv` and `.dxil`, with the rule
above:

```cmake
equine_add_shaders(my_app PROFILE cs_6_6 SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/my_shader.hlsl")
```

The compiled files are written to `<build>/shaders/`, and `EQUINE_SHADER_DIR` is defined on
the target with that path. `equine_add_shaders` is always available when RI is configured
(including from a parent CMake project). A shader is recompiled when it or any file it
includes changes, your own `.hlsli` files included: DXC lists the includes into a depfile
next to the output. Outputs are named after the file alone (`triangle_vert.hlsl` →
`triangle_vert.spv`), so two shaders with the same file name in different directories stop
the configure with an error: give them different names.

To compile with a DXC build instead of the release's compiler, for a fix that no release has
yet, set `EQUINE_DXC_DIR` to the build's `bin` directory
([P121](../design-notes/decisions.md#p121)):

```text
cmake --preset clangcl-debug -DEQUINE_DXC_DIR=C:/path/to/DirectXShaderCompiler/build/bin
```

RI copies that build's `dxc` and `dxcompiler` into `<build>/_deps/dxc-local/`, next to the
release's DXIL signer, so the DXIL still loads on D3D12, and `equine_add_shaders` uses that copy.
The option is empty by default. Shaders already compiled are not recompiled when you set it:
delete `<build>/shaders/`.

## HLSL that works on both backends

These HLSL features compile on both targets but behave differently, or fail on one, unless you follow these rules:

- **Pass values from the vertex to the pixel shader in one struct**: see
  [below](#values-passed-to-the-pixel-shader).
- **Matrices in buffers are column-major.** A `float4x4` in a constant or structured buffer is
  read column by column unless declared `row_major`, on both backends (because
  `-fvk-use-dx-layout` gives SPIR-V D3D12's layout). With `mul(matrix, vector)`, store the matrix
  column by column from C++ (GLM's layout), or declare it `row_major float4x4` if your C++
  matrices are stored row by row. A wrong choice is silent: the image is just wrong. Put
  `row_major` on a struct member (`struct M { row_major float4x4 m; }`): DXC ignores it without
  a warning on a template argument (`StructuredBuffer<row_major float4x4>`).
- **Structured buffers are packed tightly**, as a C struct with 4-byte alignment, on both
  backends: a `float3` takes 12 bytes, and `struct { float3 a; float b; float3 c; float2 d; }`
  has a 36-byte stride. Constant buffers and root data follow other rules
  ([root data](root-data.md#one-c-struct-for-both-backends)).
- **Indexing an array in a constant buffer by a run-time value fails the SPIR-V compile** with
  the pinned DXC (`VUID-StandaloneSpirv-None-10684` on a `ConstantBuffer<T>` taken from
  `ResourceDescriptorHeap`), even for `float4` arrays. Copy the array into a local variable and
  index that, or keep indexed data in a `StructuredBuffer<T>`.
- **Pixel shaders may write `RWTexture2D` and `RWStructuredBuffer` views and use atomics** on
  both backends (Vulkan's `fragmentStoresAndAtomics`, on by RI wherever the GPU has it, which
  every desktop GPU does). **`SV_ClipDistance`** outputs work the same way (`shaderClipDistance`).
- **Reading back through `RWTexture2D<T>`** (a load, not only a store) is not covered by
  `formatSupported(..., TextureUsage::eStorage)`, which checks that a shader can write the
  format. Loads of 8- and 16-bit formats depend on the GPU (Vulkan: storage reads without a
  format; D3D12: typed UAV loads); read through a `ReadView` of the same texture when you can.
- **Clip space matches D3D12 on both backends:** y points up, and depth runs from 0 (near) to 1
  (far). Build projection matrices for a 0-to-1 depth range (with GLM, define
  `GLM_FORCE_DEPTH_ZERO_TO_ONE`), not OpenGL's -1-to-1 range
  ([rendering](rendering.md#clip-space-points-up-on-both-backends)).

## 64-bit atomics on RWByteAddressBuffer

The `RWByteAddressBuffer` methods `InterlockedAdd64`, `InterlockedMin64`, `InterlockedMax64`,
`InterlockedAnd64`, `InterlockedOr64`, `InterlockedXor64`, `InterlockedExchange64`,
`InterlockedCompareExchange64` and `InterlockedCompareStore64` work on D3D12 wherever
`DeviceLimits::int64BufferAtomics` is true. On Vulkan they need two things that 64-bit
atomics on a `RWStructuredBuffer<uint64_t>` do not ([P121](../design-notes/decisions.md#p121)):

- **A DXC with the fix.** The pinned DXC (1.9.2609) fails on most of these methods with
  `method unimplemented`. Worse, it compiles the unsigned `InterlockedMin64` and
  `InterlockedMax64` to a 32-bit atomic on the low half of the value, with no error. Until a
  release has the fix, build DXC from the branch that has it and point `EQUINE_DXC_DIR` at it
  ([above](#in-cmake)).
- **Untyped pointers on the device.** `DeviceLimits::int64RawBufferAtomics` tells you whether
  the GPU has them (Vulkan's `VK_KHR_shader_untyped_pointers`). NVIDIA's driver has them;
  AMD's Windows driver (26.8.1) does not.

### Why Vulkan needs untyped pointers

DXC turns a `RWByteAddressBuffer` into a SPIR-V buffer holding an array of 32-bit integers, so
every pointer into it points to a 32-bit integer. A 64-bit atomic needs a pointer to a 64-bit
integer: the atomic instruction requires the type it points to to match the type of its value.
On a CPU you would cast the pointer (`uint32_t *` to `uint64_t *`). Vulkan shaders cannot:
SPIR-V for Vulkan uses *logical* addressing, which has no pointer casts.

The `SPV_KHR_untyped_pointers` extension lifts that limit. An untyped access chain names the type
it reads the memory as, so the fixed DXC reads the same buffer as an array of 64-bit integers
(at the byte offset divided by 8) and gets a real 64-bit pointer. Such a shader declares the
`UntypedPointersKHR` capability, and only runs on a device with the extension.

The other ways to get a 64-bit pointer are worse:

- **A second descriptor of the same buffer**, typed as 64-bit integers. Vulkan allows two
  descriptors that alias one buffer, and every GPU supports it, but DXC would have to create and
  track a second variable for each such buffer, through function calls and copies. It is the
  possible later fallback for GPUs without untyped pointers.
- **A buffer address** (`bufferDeviceAddress`): a `RWByteAddressBuffer` taken from the
  descriptor heap has no address the shader can read.
- **Two 32-bit atomics**: two separate operations are not one 64-bit atomic; another thread can
  run between them.

### The portable form

A `RWStructuredBuffer<uint64_t>` already has 64-bit elements, so its pointers point to 64-bit
integers and it needs neither the fixed DXC nor the extension. It works on every GPU where
`int64BufferAtomics` is true, AMD's Vulkan driver included. Prefer it when the data can live in
its own 64-bit buffer, and keep `RWByteAddressBuffer` for buffers that mix types:

```hlsl
RWStructuredBuffer<uint64_t> counters = ResourceDescriptorHeap[root.countersSlot];
InterlockedAdd(counters[index], value); // 64-bit atomic, on both backends with the pinned DXC
```

## Values passed to the pixel shader

The vertex shader (or mesh shader) outputs a position and per-vertex attributes such as a color,
texture coordinates, or a normal. With tessellation or a geometry shader, the last of those
stages (geometry, else domain) plays this part: "the vertex shader" below means the stage just
before the pixel shader. The GPU interpolates them across each triangle and gives them to the
pixel shader as its inputs. Each backend pairs outputs and inputs its own way:

- **Vulkan** numbers the values (their *location*) in the order they are declared, leaving
  out `SV_Position`, and pairs equal numbers.
- **D3D12** places the values in *registers*, in the order they are declared, `SV_Position`
  included, and pairs equal registers.

Neither pairs them by name. So the rules are:

1. **Use one struct.** Return it from the vertex shader and take the same struct in the pixel
   shader. This always works.
2. A pixel shader that declares its own inputs lists the **same values in the same order**,
   `SV_Position` included, and may leave out only values **at the end**.
3. Leaving out a value in the middle breaks both backends. If the vertex shader outputs `uv`
   then `normal` and the pixel shader takes only `normal`, Vulkan gives it the `uv` (silently:
   the image is just wrong) and D3D12 refuses the pipeline.

Values the GPU generates for the pixel shader (such as `SV_IsFrontFace` or `SV_SampleIndex`) are
not outputs of the preceding stage and may be declared in any order.

In [validation builds](validation.md), `createGraphicsPipeline` checks rules 2 and 3 on both backends
([P101](../design-notes/decisions.md#p101)), matching values by semantic:

```text
programmer error: createGraphicsPipeline: the pixel shader reads NORMAL0 at location 0, but the
vertex shader writes it at location 1: ...; pass them in one struct (P101)
```

One case is visible only on D3D12: a pixel shader that leaves out `SV_Position` at the start
while taking the values after it. Vulkan has no location for `SV_Position`, so it works there,
and D3D12 refuses it. The check relies on the names DXC gives the values in SPIR-V; shaders
from another compiler are not checked on Vulkan.

## What RI checks at pipeline creation

[`createComputePipeline`](../reference/pipeline.md) and
[`createGraphicsPipeline`](../reference/graphicsPipeline.md) inspect each shader's bytecode and
report a readable **programmer error** when:

- the bytecode is not valid SPIR-V (Vulkan backend) or not valid DXIL (D3D12 backend);
- on Vulkan, there is no entry point named `main`, or the shader stage does not match the
  pipeline stage (on D3D12, the D3D12 runtime checks stage compatibility when creating the
  pipeline state);
- a shader declares more than one root data block (or, on D3D12, declares anything other than
  one `b0` constant buffer in the reserved `space999`);
- a shader declares a resource at a register or binding instead of using the descriptor heap
  (`declared resources are not supported yet; reach resources through ResourceDescriptorHeap[]`,
  [P30](../design-notes/decisions.md#p30));
- on Vulkan, `SamplerDescriptorHeap` is at set 0, binding 1 (DXC's default): the message tells
  you to add `-fvk-bind-sampler-heap 0 1`;
- on Vulkan, a shader reads `SV_VertexID` and was compiled without
  `-fvk-support-nonzero-base-vertex`, or reads `SV_InstanceID` and was compiled without
  `-fvk-support-nonzero-base-instance` ([P117](../design-notes/decisions.md#p117)). RI sees the
  flags through the `DrawParameters` capability DXC adds with them, so a shader that adds
  `SV_StartVertexLocation` or `SV_StartInstanceLocation` back is accepted. One case is not
  caught: a shader compiled without the flags that reads both `SV_InstanceID` and
  `SV_StartInstanceLocation` (or the vertex pair) counts the offset twice;
- on Vulkan, a shader uses untyped pointers (DXC's form of the `RWByteAddressBuffer` 64-bit
  atomics, [above](#64-bit-atomics-on-rwbyteaddressbuffer)) on a device without
  `VK_KHR_shader_untyped_pointers` (validation builds only, [P121](../design-notes/decisions.md#p121));
- in `createGraphicsPipeline`, two stages declare different root data sizes.

Root data larger than the device allows (`device.limits.maxRootDataSize`) is an **unsupported**
error ([Root data](root-data.md)).

## Related decisions

- [P4](../design-notes/decisions.md#p4): HLSL with one DXC for both targets.
- [P29](../design-notes/decisions.md#p29): RI consumes bytecode only.
- [P54](../design-notes/decisions.md#p54): the shader is the source of truth; one layout rule.
- [P67](../design-notes/decisions.md#p67): RI's own DXIL reader.
- [P93](../design-notes/decisions.md#p93): the pinned DXC and `equine_add_shaders`.
- [P94](../design-notes/decisions.md#p94): the sampler set rule.
- [P121](../design-notes/decisions.md#p121): 64-bit atomics on `RWByteAddressBuffer`, and `EQUINE_DXC_DIR`.
