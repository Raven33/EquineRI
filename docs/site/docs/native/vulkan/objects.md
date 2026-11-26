---
symbols: [RI::Vk::native, RI::Vk::NativeDescriptorHeap, RI::Vk::NativePipeline, RI::Vk::NativeTexture]
---

# Vulkan: native handles of RI objects

## What it does

The core RI objects have `RI::Vk::native(...)` overloads in `<RI/Vk/Native.hpp>` that return
the underlying Vulkan handle(s) ([P84](../../design-notes/decisions.md#p84)). Use these handles
to call Vulkan functions that RI does not wrap, such as naming objects for debuggers, querying
properties, or recording native commands.

| RI object | `RI::Vk::native(...)` returns |
|---|---|
| `Device` | `NativeDevice`: instance, physical device, device, function table, graphics queue, API version, and layout mode (see [device creation](device-creation.md)) |
| `Memory` | `VkDeviceMemory` |
| `Buffer` | `VkBuffer` |
| `DescriptorHeap` | `NativeDescriptorHeap`: the `VkDescriptorPool` and the two `VkDescriptorSet` handles (`resourceSet` at set 0 for views, `samplerSet` at set 1 for samplers) |
| `Pipeline` | `NativePipeline`: the `VkPipeline` and its `VkPipelineLayout` |
| `CommandList` | `VkCommandBuffer` |
| `Texture` | `NativeTexture`: the `VkImage` and `restingLayout` (the `VkImageLayout` it rests in) |
| `TextureView` | `VkImageView` |
| `QueryPool` | `VkQueryPool` |

The returned handles are **borrowed**: RI owns them and destroys them when you destroy the RI
object (unless you imported the object).

## Signature

--8<-- "generated/signatures/RI.Vk.native.md"

--8<-- "generated/signatures/RI.Vk.NativeDescriptorHeap.md"

--8<-- "generated/signatures/RI.Vk.NativePipeline.md"

--8<-- "generated/signatures/RI.Vk.NativeTexture.md"

## Example: name a buffer

```cpp
--8<-- "snippets/vulkan/native-device.cpp:object-handles"
```

## Example: a native command in an RI command list

```cpp
--8<-- "snippets/vulkan/native-device.cpp:native-command"
```

Device-level functions such as `vkCmdFillBuffer` go through the device's function table,
`RI::Vk::native(device).functions` ([P89](../../design-notes/decisions.md#p89)).

## Example: a native command on an RI texture

RI hides image layouts ([Image layouts are RI's business](../../concepts/layouts.md)), but a
native command may need a specific layout. `NativeTexture::restingLayout` is the `VkImageLayout`
the texture is in between RI operations; it depends on the texture's usage and format and on
the device's [layout mode](device-creation.md#example-force-a-layout-mode). Transition the
texture out of `restingLayout`, record the native command, and transition it back:

```cpp
--8<-- "snippets/vulkan/native-device.cpp:native-texture"
```

## Example: a query pool

```cpp
--8<-- "snippets/vulkan/native-device.cpp:native-query-pool"
```

## The same in native code

=== "RI"

    ```cpp
    --8<-- "snippets/vulkan/native-device.cpp:object-handles"
    ```

=== "Vulkan"

    In a plain Vulkan program you already hold these handles; see
    [`createBuffer`](../../reference/buffer.md) and the other reference pages for how each is
    created.

=== "D3D12"

    The D3D12 equivalents: [D3D12: native objects](../d3d12/objects.md).

## Rules

- Do not destroy or free a handle that RI owns; destroy the RI object instead.
- If you record native commands directly on `RI::Vk::native(cmd)` between RI commands, leave
  the state RI relies on unchanged: the bound pipeline, its pipeline layout, the descriptor
  heap's sets, push constants, and (inside a rendering section) the viewport, scissor, and
  stencil reference. Commands that bind no state (such as fills, copies, queries, and debug
  labels) are safe on their own. If your native commands change state or texture layouts, wrap
  them in a [native section](../sections.md) (`beginNative` / `endNative`) so RI saves and
  restores its state ([P27](../../design-notes/decisions.md#p27),
  [P70](../../design-notes/decisions.md#p70)).
- **A texture must be in its resting layout whenever RI uses it.** Transition every texture you
  moved back to `restingLayout`—either with your own barrier or by passing it to
  `endNative`—before the next RI command that may touch it and before the command list ends
  ([P27](../../design-notes/decisions.md#p27)). RI writes shader descriptors for textures using
  `restingLayout` (`VK_IMAGE_LAYOUT_GENERAL` for storage views).
- Synchronize native work with barriers as usual; RI's [`cmdBarrier`](../../reference/cmdBarrier.md)
  covers native commands as well, by pipeline stage.
- A descriptor written natively into `NativeDescriptorHeap::resourceSet` (set 0) must use a
  type from RI's mutable descriptor list: sampled image, storage image, uniform texel buffer,
  storage texel buffer, uniform buffer, storage buffer, or (when ray tracing is enabled)
  acceleration structure (`VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR`).

## Related decisions

- [P84](../../design-notes/decisions.md#p84): native access is gated.
- [P22](../../design-notes/decisions.md#p22): native resources are always reachable.
- [P27](../../design-notes/decisions.md#p27), [P70](../../design-notes/decisions.md#p70):
  [native sections](../sections.md).
- [P89](../../design-notes/decisions.md#p89): the per-device function table.
- [P94](../../design-notes/decisions.md#p94): the heap's sets.
