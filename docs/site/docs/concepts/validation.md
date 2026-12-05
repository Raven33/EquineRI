# Validation

## What it is

A **validation build** is a build where extra checking is compiled in: the native
validation layers of Vulkan and D3D12 **and** RI's own checks. It is controlled by a
compile-time switch, `EQUINE_VALIDATION`, rather than a runtime option
([P21](../design-notes/decisions.md#p21)). When `EQUINE_VALIDATION` is off, none of these
checks run and they add no runtime cost.

## Turning it on

Each CMake preset sets `EQUINE_VALIDATION` explicitly: `ON` for the `debug` presets
(`clang-debug`, `clangcl-debug`), and `OFF` for the `release` and `bench` presets (as well as
by default when configuring without a preset). To override a preset's setting:

```text
cmake --preset clang-debug -DEQUINE_VALIDATION=OFF
```

The switch is exposed to your code as the preprocessor macro `EQUINE_VALIDATION` (`0` or
`1`), defined for every target that links `EquineRI`.

## What a validation build turns on

=== "RI"

    RI enables validation automatically when you call `createDevice`; there is no separate
    setup function to call.

    - The backend's native validation layer is enabled (see the Vulkan and D3D12 tabs).
    - Native validation errors go to the [error channel](error-channel.md) as **programmer
      errors**. Under today's error-channel policy, the program prints the message and aborts
      on the first error; warnings are printed to standard error and execution continues.
    - RI's own checks are active (see below).

=== "Vulkan"

    - The device's `VkInstance` loads `VK_LAYER_KHRONOS_validation`. If the layer is not
      installed, `createDevice` reports an `eUnsupported` error telling you to install the
      Vulkan SDK or your distribution's validation-layers package.
    - A debug messenger receives warnings and errors. Errors of the validation type go to
      the [error channel](error-channel.md) as programmer errors; all other messages
      (warnings, performance messages, and non-validation errors such as loader errors from a
      stale driver manifest) are printed to standard error with an `[EquineRI] Vulkan warning:`
      or `[EquineRI] Vulkan error:` prefix instead of aborting. Two notes the layer prints
      about RI's own settings on every run are dropped (`VALIDATION-SETTINGS`: GPU-AV with
      core checks, printf to stdout; `WARNING-Setting-Limit-Adjusted`: the descriptor limit
      GPU-AV raises), so a clean run prints no warning.
    - `VK_EXT_device_fault` is enabled when the GPU supports it, for GPU crash diagnostics
      ([P53](../design-notes/decisions.md#p53)).
    - Layer settings enable GPU-assisted validation (`gpuav_enable`, unless disabled via
      `EQUINE_GPU_VALIDATION=0`) and shader `printf` (`printf_enable` and
      `printf_to_stdout`, printed to standard output): see [Debugging](debugging.md).
    - `listGpus` never loads the validation layer: it uses a short-lived instance with no
      layers.

    Canonical Vulkan: enable the layer when you create the instance.

    ```cpp
    --8<-- "snippets/vulkan/device.cpp:create-instance"
    ```

=== "D3D12"

    - The D3D12 debug layer, GPU-based validation (unless disabled via
      `EQUINE_GPU_VALIDATION=0`), and DRED (GPU crash breadcrumbs and page-fault reports; see
      [Debugging](debugging.md)) are enabled once per process, before the first device is
      created. If the debug layer is missing, `createDevice` reports an `eUnsupported` error
      asking you to check that the Agility SDK runtime (`D3D12\d3d12SDKLayers.dll`) is next
      to the executable.
    - Debug-layer error and corruption messages go to the [error channel](error-channel.md)
      through `ID3D12InfoQueue1` as programmer errors; warnings are printed to standard error,
      except the note that a clear has no optimized clear value: RI's textures never take one.
      If `ID3D12InfoQueue1` is unavailable, RI prints a notice to standard error and debug
      messages reach only the debugger output.
    - The DXGI debug factory (`DXGI_CREATE_FACTORY_DEBUG`) is not used because it requires
      Windows' optional Graphics Tools.

    Canonical D3D12: enable the debug layer before creating the device.

    ```cpp
    --8<-- "snippets/d3d12/device.cpp:debug-layer"
    ```

## What RI checks itself

The native layers already check the underlying API thoroughly, and GPU-assisted validation
checks shader accesses. RI does **not** duplicate those checks. Instead, it checks only what
the native layers cannot see: **RI's own rules** ([P88](../design-notes/decisions.md#p88)).
Examples include:

- using an object after it was destroyed (RI objects are copyable value structs, so the
  native layer cannot tell which copy is stale). When the object was given a name at creation
  or with `setName`, the error message includes that name for the last 4,096 named objects
  destroyed ([P106](../design-notes/decisions.md#p106));
- using a texture placed over aliased memory before calling `cmdDiscard`;
- passing root data whose size does not match the shader's declared size, writing a
  descriptor slot past the heap's count, reusing or destroying a command list before the GPU
  has finished its last submission, or calling a [device-thread](threads.md) function from another thread.

`destroyDevice` on a device that was never created or was already destroyed is always checked
and reported as a programmer error in every build, whether validation is enabled or not.

### How a check works

This section is for readers of RI's source code, or anyone writing checks for their own
helpers in the same style ([P91](../design-notes/decisions.md#p91)).

1. A **check** is a plain function in `src/RI/Validation/` that returns a `CheckResult`
   (`std::optional<std::string>`): empty when the rule holds, or an error message when it
   fails. A check never calls `reportError` itself, so GPU-free unit tests can call it
   directly in any build configuration.
2. Backend functions run checks with `EQ_VALIDATE(check(...));`. When `EQUINE_VALIDATION` is
   on, a failed check is reported as a programmer error. When `EQUINE_VALIDATION` is off,
   `EQ_VALIDATE` expands to `((void)0)` and **its argument is not evaluated**, so a check
   can safely do non-trivial work.
3. Use-after-destroy detection uses an `ObjectTracker` owned by each device in validation
   builds: every created object receives a unique ID from a process-wide counter, destroying
   any copy marks that ID dead for all copies, and IDs are never reused (so an object from
   another device or a default-constructed object with ID `0` is also caught).

Because `reportError` captures `std::source_location::current()` at the `EQ_VALIDATE` call
site, the reported location is the RI backend function that ran the check, not your call
site.

## Related decisions

- [P21](../design-notes/decisions.md#p21): validation is a compile-time flag; on for debug
  presets, off for release and bench.
- [P88](../design-notes/decisions.md#p88): RI checks only what native layers cannot see;
  checks are shared functions called through `EQ_VALIDATE`.
- [P91](../design-notes/decisions.md#p91): the validation skeleton: `CheckResult`,
  `EQ_VALIDATE`, `ObjectTracker`.
- [P92](../design-notes/decisions.md#p92): what device creation turns on in validation
  builds, per backend.
- [P53](../design-notes/decisions.md#p53): crash diagnostics (DRED, device fault) come with
  the validation flag.
