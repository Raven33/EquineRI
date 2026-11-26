---
symbols: [RI::DeviceDesc, RI::Device]
---

# RI::DeviceDesc, RI::Device

## What they are

`RI::DeviceDesc` is the **description** you pass to [`RI::createDevice`](createDevice.md).
Today it holds one field, `gpu`, which selects the GPU to open. Descriptions in RI are plain
structs filled with C++20 designated initializers; any field you leave out keeps its default
value, so new fields can be added later without breaking existing code
([P86](../design-notes/decisions.md#p86)).

`RI::Device` is the struct `createDevice` returns. It has three public fields and an
`internal` field that holds the backend's private state (never read or modify `internal`):

- `gpu`: a fresh [`RI::Gpu`](listGpus.md) description of the GPU the device runs on, read
  during device creation.
- `limits`: what this device allows (see [`RI::DeviceLimits`](DeviceLimits.md)).
- `graphicsQueue`: the queue you submit command lists to (see [`RI::submit`](submit.md)). It
  is the only queue in this version ([P37](../design-notes/decisions.md#p37)).

A `Device` is a **thin value** ([P81](../design-notes/decisions.md#p81)): copying it is cheap,
and every copy refers to the same underlying device. It has no C++ destructor and owns no
resources in the RAII sense, so you must destroy it explicitly with
[`RI::destroyDevice`](createDevice.md) exactly once when you are done with it.

## Signature

--8<-- "generated/signatures/RI.DeviceDesc.md"

--8<-- "generated/signatures/RI.Device.md"

The device struct is defined by each backend (`RI::Vk::Device`, `RI::D3D12::Device`) with the
same public fields ([P83](../design-notes/decisions.md#p83)); `RI::Device` names the one you
build with.

## Example

```cpp
--8<-- "snippets/ri/device.cpp:create-device"
```

## The same in native code

Neither Vulkan nor D3D12 has a device description struct like `RI::DeviceDesc`; the native
equivalent is the arguments passed to the native device-creation call.

=== "RI"

    ```cpp
    --8<-- "snippets/ri/device.cpp:create-device"
    ```

=== "Vulkan"

    `VkDeviceCreateInfo` plays the role of `DeviceDesc`, and `VkDevice` and `VkQueue` play
    the role of `RI::Device`.

    ```cpp
    --8<-- "snippets/vulkan/device.cpp:create-device"
    ```

=== "D3D12"

    The adapter and minimum feature level passed to `D3D12CreateDevice` play the role of
    `DeviceDesc`, and `ID3D12Device` and `ID3D12CommandQueue` play the role of `RI::Device`.

    ```cpp
    --8<-- "snippets/d3d12/device.cpp:create-device"
    ```

## Reaching the native objects

The native handles behind a `Device` (such as `VkInstance`, `VkPhysicalDevice`, `VkDevice`,
and `VkQueue` on Vulkan, or `IDXGIFactory6`, `IDXGIAdapter1`, `ID3D12Device`, and
`ID3D12CommandQueue` on D3D12) are not public fields. You reach them by including the
backend's native header (`<RI/Vk/Native.hpp>` or `<RI/D3D12/Native.hpp>`) and calling
`RI::Vk::native(device)` or `RI::D3D12::native(device)`. See
[Native access](../native/index.md).

## Rules and errors

- `DeviceDesc::gpu` must come from [`RI::listGpus`](listGpus.md); otherwise
  `createDevice` reports a **programmer error**.
- Do not modify `internal` or copy it from one `Device` to another.

## Related decisions

- [P81](../design-notes/decisions.md#p81): thin value objects.
- [P82](../design-notes/decisions.md#p82): plain structs with public fields; hidden state in
  `internal`.
- [P84](../design-notes/decisions.md#p84): native handles only through the native header.
- [P86](../design-notes/decisions.md#p86): descriptions with designated initializers.
- [P92](../design-notes/decisions.md#p92): the device owns its instance (Vulkan) or factory
  (D3D12).
