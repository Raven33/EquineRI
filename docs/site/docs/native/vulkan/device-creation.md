---
symbols: [RI::Vk::DeviceFeatures, RI::Vk::defaultDeviceFeatures, RI::Vk::NativeDeviceAdditions, RI::Vk::createDevice, RI::Vk::native, RI::Vk::NativeDevice, RI::Vk::LayoutMode]
---

# Vulkan: device creation

## What it does

[`RI::createDevice`](../../reference/createDevice.md) enables the Vulkan extensions RI uses
and every feature the GPU supports, except robustness and capture/replay features. When you
need something else—such as robust buffer access to debug an out-of-bounds read, or an
extension RI does not enable—the Vulkan backend provides `RI::Vk::createDevice`, which takes
a `NativeDeviceAdditions` struct ([P60](../../design-notes/decisions.md#p60),
[P92](../../design-notes/decisions.md#p92)). All of these declarations live in
`<RI/Vk/Native.hpp>`.

You can customize the created device in three ways, and you can combine them:

1. **Change RI's features.** `RI::Vk::defaultDeviceFeatures(gpu)` returns the features RI
   would enable by default, packed into a plain struct of Vulkan feature structures.
   Modify any field and pass a pointer to the struct in `.features`.
2. **Add extensions.** List extra extension names in `.extensions`; RI enables them
   alongside its own extensions.
3. **Add feature structures RI does not know.** Pass a chain in `.pNext`. RI appends your
   chain after its own feature chain without modifying it.

A fourth field, `.layoutMode`, is for testing and measuring: it forces how the Vulkan
backend hides image layouts (see below). A fifth field, `.hostBarrierAtEnd`, is also for
measuring: turning it off skips `cmdEnd`'s barrier to the host, so CPU reads after a
timeline point are no longer guaranteed to see GPU writes.

## Signature

--8<-- "generated/signatures/RI.Vk.DeviceFeatures.md"

--8<-- "generated/signatures/RI.Vk.defaultDeviceFeatures.md"

--8<-- "generated/signatures/RI.Vk.NativeDeviceAdditions.md"

--8<-- "generated/signatures/RI.Vk.createDevice.md"

## Example: turn robustness on

```cpp
--8<-- "snippets/vulkan/native-device.cpp:robustness"
```

## Example: an extension with its feature structure

```cpp
--8<-- "snippets/vulkan/native-device.cpp:extension"
```

## Example: force a layout mode

```cpp
--8<-- "snippets/vulkan/native-device.cpp:layout-mode"
```

The Vulkan backend hides image layouts in one of three **layout modes**
([P78](../../design-notes/decisions.md#p78)), described in
[Image layouts are RI's business](../../concepts/layouts.md):

--8<-- "generated/signatures/RI.Vk.LayoutMode.md"

| `layoutMode` | Effect |
|---|---|
| `eAuto` (default) | Selects `eUnified` when `VK_KHR_unified_image_layouts` is enabled with its `unifiedImageLayouts` feature, and `eTransitions` otherwise |
| `eUnified` | Every texture rests in `VK_IMAGE_LAYOUT_GENERAL` with no layout switches; requires `VK_KHR_unified_image_layouts` and `unifiedImageLayouts` (reports an **unsupported** error otherwise) |
| `eGeneral` | Mode G: every texture rests in `VK_IMAGE_LAYOUT_GENERAL` without the extension, with no layout switches |
| `eTransitions` | Mode T: each texture rests in a layout chosen from its usage flags, and RI switches layouts around its own operations |

Your RI code is identical in every mode ([P16](../../design-notes/decisions.md#p16)); only
native code that touches RI's textures sees the difference, through each texture's resting
layout ([Vulkan: native handles](objects.md)). `NativeDevice::layoutMode` reports the mode in
use, never `eAuto`.

## The same in native code

In plain Vulkan, you build the feature chain yourself. RI's `DeviceFeatures` is that chain,
already filled in, without the `sType` / `pNext` bookkeeping.

=== "RI"

    ```cpp
    --8<-- "snippets/vulkan/native-device.cpp:robustness"
    ```

=== "Vulkan"

    ```cpp
    --8<-- "snippets/vulkan/device.cpp:create-device"
    ```

=== "D3D12"

    D3D12 has no feature enable step: the equivalent is a hook that runs before the device
    is created. See [D3D12: device creation](../d3d12/device-creation.md).

## Rules

- **`sType` and `pNext` in `DeviceFeatures` are ignored.** RI sets `sType` and links the
  structures itself.
- **Unused extension structs are ignored.** Fields for extensions RI does not enable on this
  GPU are not linked into `VkDeviceCreateInfo` (for example, `mesh` on a GPU without
  `VK_EXT_mesh_shader`). `v14` is linked only on Vulkan 1.4 devices.
- **RI turns off features whose prerequisites are off.** After applying your
  `DeviceFeatures`, RI disables unsupported combinations so `vkCreateDevice` stays valid:
  update-after-bind for uniform, storage, and texel buffers when `robustBufferAccess` is
  enabled on a GPU whose `robustBufferAccessUpdateAfterBind` property is false;
  `multiviewMeshShader` when `multiview` is off; `accelerationStructure` when
  `bufferDeviceAddress` is off; `rayQuery` when `accelerationStructure` is off; and
  `primitiveFragmentShadingRateMeshShader` and `unifiedImageLayoutsVideo`, which require
  extensions RI does not enable.
- **Do not put RI's structures in `pNext`**, nor their single-feature equivalents (for
  example, `VkPhysicalDeviceImageRobustnessFeatures`, which duplicates
  `v13.robustImageAccess`): Vulkan forbids chaining the same feature twice. Change
  `DeviceFeatures` instead.
- `defaultDeviceFeatures` opens a short-lived Vulkan instance to query the GPU's supported
  features. Call it with a `Gpu` from `listGpus`.
- RI's own commands require several features (such as mutable descriptors, timeline
  semaphores, buffer device addresses, `synchronization2`, descriptor indexing with
  update-after-bind, dynamic rendering, separate depth-stencil layouts, and host query
  reset). Turning any required feature off in `DeviceFeatures` makes `createDevice` report
  an **unsupported** error that names the missing feature. `mutableDescriptor` corresponds to
  `VK_EXT_mutable_descriptor_type`, which RI's
  [descriptor heaps](../../concepts/descriptors.md) are built on.
- Requesting an extension or feature that the GPU does not support makes `vkCreateDevice`
  fail, which RI reports as **unsupported** through the
  [error channel](../../concepts/error-channel.md).

## Native handles

--8<-- "generated/signatures/RI.Vk.NativeDevice.md"

--8<-- "generated/signatures/RI.Vk.native.md"

```cpp
--8<-- "snippets/vulkan/native-device.cpp:native-handles"
```

RI loads Vulkan with **volk** and never links the system loader
([P89](../../design-notes/decisions.md#p89)):

- **Device-level functions** (`vkCmd*`, `vkCreateBuffer`, `vkDeviceWaitIdle`, ...): call them
  through `NativeDevice::functions`, which is the device's own `VolkDeviceTable` and skips
  the loader's dispatch.
- **Core instance-level functions** (`vkGetPhysicalDeviceProperties`, ...): call them
  directly; volk provides them as globals.
- **Instance extension functions**: fetch them with
  `vkGetInstanceProcAddr(instance, "...")`. Volk's globals follow the most recently created
  instance, which may lack the extension.

The returned handles are borrowed: RI destroys them in `destroyDevice`.

## Related decisions

- [P60](../../design-notes/decisions.md#p60): everything supported except robustness;
  native additions at creation.
- [P92](../../design-notes/decisions.md#p92): `DeviceFeatures`, `defaultDeviceFeatures`,
  `extensions` and `pNext`; why replacing RI's structures by `sType` was rejected.
- [P84](../../design-notes/decisions.md#p84): native access is gated.
- [P89](../../design-notes/decisions.md#p89): volk and the per-device function table.
- [P78](../../design-notes/decisions.md#p78): the layout modes and the option to force one.
