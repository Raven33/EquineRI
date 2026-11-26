# Native access

RI exposes the underlying Vulkan and D3D12 objects so you can use features RI does not
wrap, such as a new extension or an experimental D3D12 feature
([P22](../design-notes/decisions.md#p22)).

Native access is **gated** ([P84](../design-notes/decisions.md#p84)): RI's portable headers
(`<RI/RI.hpp>` and the headers it includes) contain no Vulkan or D3D12 types. To reach
native objects, you must do both of the following:

1. Include the backend's native header: `<RI/Vk/Native.hpp>` for Vulkan or
   `<RI/D3D12/Native.hpp>` for D3D12.
2. Qualify the call with the backend namespace, such as `RI::Vk::native(device)` or
   `RI::D3D12::native(device)`, rather than `RI::native(device)`. Including `<RI/RI.hpp>`
   alone does not bring native functions into `RI::`.

Code that must compile on both backends guards each backend-specific section with
`#if EQUINE_BACKEND_VULKAN` or `#elif EQUINE_BACKEND_D3D12` (the build defines the macro
for whichever backend the target links):

```cpp
--8<-- "snippets/ri/native-access.cpp:includes"
```

```cpp
--8<-- "snippets/ri/native-access.cpp:per-backend"
```

Native code for one backend fails to compile when building for the other, so an unguarded
call is caught at build time.

## Pages

| Backend | Page | What you can do |
|---|---|---|
| Vulkan | [Device creation](vulkan/device-creation.md) | Change the features RI enables (for example, robustness), add Vulkan extensions and `pNext` feature structures, or reach the instance, physical device, device, queue, and device function table. |
| Vulkan | [Native handles](vulkan/objects.md) | Retrieve the `VkDeviceMemory`, `VkBuffer`, `VkImage` (and resting layout), `VkImageView`, descriptor sets, `VkQueryPool`, pipeline, and command buffer behind RI objects. |
| D3D12 | [Device creation](d3d12/device-creation.md) | Run a callback just before `D3D12CreateDevice` (for example, to enable experimental features), or reach the DXGI factory, adapter, device, and command queue. |
| D3D12 | [Native objects](d3d12/objects.md) | Retrieve the `ID3D12Heap`, `ID3D12Resource` (and resting layout for textures), descriptor heaps, query heap, pipeline state, root signature, and command list behind RI objects. |
| Both | [Native sections](sections.md) | Record native commands in the middle of an RI command list with `beginNative` and `endNative` ([P27](../design-notes/decisions.md#p27), [P70](../design-notes/decisions.md#p70)). |
| Both | [Importing native objects](import.md) | Wrap natively created memory, buffers, textures, and pipelines as RI objects, and write native descriptors into a heap ([P77](../design-notes/decisions.md#p77)). |
