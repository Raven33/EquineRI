# Shader compiler

## What it does

RI consumes shader bytecode only ([P29](../design-notes/decisions.md#p29)). `<RI/Helpers/ShaderCompiler.hpp>` compiles HLSL at run
time through the DXC library using RI's compile rule ([P93](../design-notes/decisions.md#p93), [P94](../design-notes/decisions.md#p94)):
it produces SPIR-V when RI is built for Vulkan, and DXIL when RI is built for D3D12. The
same rule compiles the shaders for RI's tests at build time.

- `createShaderCompiler(dxcLibrary)` loads a DXC shared library (`libdxcompiler.so` on Linux,
  `dxcompiler.dll` on Windows) at the path `dxcLibrary`, or loads the build's pinned DXC library when
  `dxcLibrary` is `nullptr` (the default). If the library cannot be loaded or initialized, it
  reports an `ErrorCategory::eUnsupported` error. Call `destroyShaderCompiler` when you are
  done with the compiler.
- `compileShader(compiler, source)` compiles a `ShaderSource` containing the HLSL `code`,
  target `profile` (such as `cs_6_6`, `vs_6_6`, or `lib_6_8`), `entry` (defaulting to
  `"main"`, omitted for `lib_` profiles; on Vulkan another entry is renamed `main` in the
  SPIR-V, the name pipelines look up), `name` for diagnostic messages (defaulting to
  `"shader.hlsl"`), `includeDirectories`, `defines` (`NAME` or `NAME=VALUE`), and `arguments` (more DXC
  arguments, passed after RI's own). RI's
  shader include directory (which provides `<equine/root.hlsli>`) is always added to the
  include search path.
- `compileShader` returns a `CompiledShader` with `bytecode` (empty if compilation fails)
  and `messages` (DXC's warnings and errors, or `"DXC could not run"` if DXC fails to start).
- `linkShaders(compiler, link)` links DXIL libraries (`lib_6_x` bytecode from `compileShader`)
  into one shader of `profile` with the entry point `entry`
  ([P125](../design-notes/decisions.md#p125)): one library declares a function that another
  defines and exports. Pass `-exports <name;name>` in `arguments` to keep only the functions
  a link needs. D3D12 only: DXC has no SPIR-V linker, so on Vulkan it returns no bytecode and
  a message; compile the sources as one unit there.

Each `ShaderCompiler` is not thread-safe and must be used by only one thread at a time. To
compile shaders in parallel, create one `ShaderCompiler` per thread; you can then also create
pipelines on those threads ([threads](../concepts/threads.md)).

## Example

```cpp
--8<-- "snippets/ri/helpers.cpp:compiler"
```

## How to roll your own

Call `dxc` or the DXC library with RI's arguments, as `equine_add_shaders` does in
`cmake/EquineDXC.cmake`:

- For both backends, pass `-T <profile> -E main -HV 2021 -I <RI's shaders directory>`
  (`equine_add_shaders` also passes `-WX`).
- For Vulkan (SPIR-V), also pass `-spirv -fspv-target-env=vulkan1.3 -fvk-use-dx-layout -fvk-bind-sampler-heap 0 1
  -fvk-support-nonzero-base-vertex -fvk-support-nonzero-base-instance -fvk-stage-io-order=alpha
  -fspv-enable-maximal-reconvergence`.
- For D3D12 (DXIL), no extra arguments are required (`equine_add_shaders` adds
  `-Qstrip_reflect -Qstrip_debug` to prove RI does not need reflection). Library profiles
  (`lib_*`) compile to DXIL only and omit `-E`.
