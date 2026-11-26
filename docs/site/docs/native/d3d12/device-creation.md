---
symbols: [RI::D3D12::NativeDeviceAdditions, RI::D3D12::createDevice, RI::D3D12::native, RI::D3D12::NativeDevice]
---

# D3D12: device creation

## What it does

D3D12 has no feature-enable step at device creation: once the device exists, everything
the GPU supports is available. A few operations must still happen **before**
`D3D12CreateDevice`, such as calling `D3D12EnableExperimentalFeatures` for preview shader
models. For those, the D3D12 backend provides `RI::D3D12::createDevice` alongside
[`RI::createDevice`](../../reference/createDevice.md). It accepts a
`NativeDeviceAdditions` struct with a `beforeDeviceCreation` callback that RI invokes just
before creating the device ([P60](../../design-notes/decisions.md#p60),
[P92](../../design-notes/decisions.md#p92)). All of these declarations live in
`<RI/D3D12/Native.hpp>`.

Step by step:

1. Write a callback with the signature `void hook(IDXGIAdapter1 *adapter, void *user)`.
2. Pass it in `NativeDeviceAdditions::beforeDeviceCreation`, and pass any context pointer it
   needs in `NativeDeviceAdditions::user`.
3. Call `RI::D3D12::createDevice(desc, additions)`: RI selects the `IDXGIAdapter1` for
   `desc.gpu`, calls `beforeDeviceCreation(adapter, user)` if non-null, and then calls
   `D3D12CreateDevice`.

## Signature

--8<-- "generated/signatures/RI.D3D12.NativeDeviceAdditions.md"

--8<-- "generated/signatures/RI.D3D12.createDevice.md"

## Example

```cpp
--8<-- "snippets/d3d12/native-device.cpp:hook"
```

```cpp
--8<-- "snippets/d3d12/native-device.cpp:create-with-hook"
```

## The same in native code

=== "RI"

    ```cpp
    --8<-- "snippets/d3d12/native-device.cpp:create-with-hook"
    ```

=== "Vulkan"

    Vulkan needs no hook: what must be decided before creation is the feature chain and
    the extension list, which RI exposes directly. See
    [Vulkan: device creation](../vulkan/device-creation.md).

=== "D3D12"

    ```cpp
    --8<-- "snippets/d3d12/device.cpp:experimental-features"
    ```

    What to watch for: experimental features apply to the whole process and need Windows
    developer mode. Enable them before *any* device is created on the adapter.

## The Agility SDK exports

A D3D12 executable must export the Agility SDK version and path, or Windows loads its own,
older D3D12 runtime. Exporting those symbols from a library has no effect. Include
`<D3D12AgilityExports.hpp>` and invoke `EQUINE_D3D12_AGILITY_SDK_EXPORTS()` at namespace
scope in exactly one `.cpp` file of each D3D12 executable
([P55](../../design-notes/decisions.md#p55)):

```cpp
--8<-- "snippets/d3d12/native-device.cpp:agility-exports"
```

In CMake, call `equine_deploy_agility_sdk(<target>)` to copy the Agility SDK runtime
(`D3D12Core.dll` and `d3d12SDKLayers.dll`) into a `D3D12/` folder next to the executable.
In plain D3D12, the same two exports look like this:

```cpp
--8<-- "snippets/d3d12/device.cpp:agility-exports"
```

## Rules

- The `beforeDeviceCreation` callback runs **only** in `RI::D3D12::createDevice`.
  `RI::listGpus` also creates short-lived devices to check each adapter, and the callback
  does not run for those.
- In validation builds (`EQUINE_VALIDATION`), the callback runs after RI enables the D3D12
  debug layer, on the `IDXGIAdapter1` that matches `desc.gpu`.
- D3D12 returns the same `ID3D12Device` for every device created on one adapter. Two RI
  devices on one GPU share that `ID3D12Device`, each holding a reference, so a feature
  enabled by one callback affects both.

## Native handles

--8<-- "generated/signatures/RI.D3D12.NativeDevice.md"

--8<-- "generated/signatures/RI.D3D12.native.md"

```cpp
--8<-- "snippets/d3d12/native-device.cpp:native-handles"
```

The returned pointers are **borrowed**: RI keeps its references and releases them in
`RI::destroyDevice`. Call `AddRef` if you need a pointer to outlive the device.

## Related decisions

- [P60](../../design-notes/decisions.md#p60): native additions at device creation, a D3D12
  pre-device hook.
- [P92](../../design-notes/decisions.md#p92): the device owns its DXGI factory; the hook; the
  shared `ID3D12Device`.
- [P55](../../design-notes/decisions.md#p55): the pinned Agility SDK and its exports.
- [P84](../../design-notes/decisions.md#p84): native access is gated.
