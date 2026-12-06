---
symbols: [RI::setName, RI::cmdBeginMarker, RI::cmdEndMarker]
---

# RI::setName, RI::cmdBeginMarker, RI::cmdEndMarker

## What it does

Object names and command markers are **always on**, in every build, including release builds
([P53](../design-notes/decisions.md#p53)).

- **Names at creation** ([P106](../design-notes/decisions.md#p106)): nine creation descriptors have
  `name` as their last field (`BufferDesc`, `TextureDesc`, `TextureViewDesc`, `ComputePipelineDesc`,
  `GraphicsPipelineDesc`, `WorkGraphDesc`, `DescriptorHeapDesc`, `QueryPoolDesc`, and
  `SwapchainDesc`), and `allocateMemory`, `createCommandList`, and
  `createAccelerationStructure` take `name` as their last argument. GPU debuggers and captures
  (RenderDoc, PIX, Nsight), native validation layers, and RI's own use-after-destroy
  messages in validation builds display these names. RI copies the string during the call, so a
  temporary string is fine. The default is an empty `std::string_view`, which skips naming. When
  a swapchain has a non-empty name, its images are named `<name> [i]` (zero-based index `i`),
  both at creation and after `resizeSwapchain`.
- `RI::setName(device, object, name)` renames an existing object on the
  [device thread](../concepts/threads.md). It accepts `Memory`, `Buffer`, `Texture`,
  `TextureView`, `DescriptorHeap`, `QueryPool`, `Pipeline`, and `CommandList`. Samplers have no
  RI object ([`writeSamplers`](writeSamplers.md)), so they cannot be named. Validation messages
  print the names of the objects they mention, not the marker regions open at the time; a GPU
  debugger capture shows the regions.
- `RI::cmdBeginMarker(cmd, name)` and `RI::cmdEndMarker(cmd)` open and close a named region of
  commands in a capture. Regions can nest, and every region opened in a command list must be
  closed in that same command list before `cmdEnd`.

Names are UTF-8. Each naming call costs a driver call, so name objects once at creation and
rename only when the name must change.

## Signature

--8<-- "generated/signatures/RI.setName.md"

--8<-- "generated/signatures/RI.cmdBeginMarker.md"

--8<-- "generated/signatures/RI.cmdEndMarker.md"

## Example

```cpp
--8<-- "snippets/ri/debugging.cpp:names"
```

```cpp
--8<-- "snippets/ri/debugging.cpp:markers"
```

## The same in native code

=== "RI"

    ```cpp
    --8<-- "snippets/ri/debugging.cpp:markers"
    ```

=== "Vulkan"

    ```cpp
    --8<-- "snippets/vulkan/debugging.cpp:names"
    ```

    ```cpp
    --8<-- "snippets/vulkan/debugging.cpp:markers"
    ```

    What to watch for: `VK_EXT_debug_utils` is an instance extension, so its functions come
    from `vkGetInstanceProcAddr`, and the instance must enable it.

=== "D3D12"

    ```cpp
    --8<-- "snippets/d3d12/debugging.cpp:names"
    ```

    ```cpp
    --8<-- "snippets/d3d12/debugging.cpp:markers"
    ```

    What to watch for: `SetName` takes UTF-16. Markers are PIX events; without the PIX
    headers, calling `ID3D12GraphicsCommandList::BeginEvent` with metadata `0` and a
    null-terminated UTF-16 string (size in bytes, including the null terminator) produces the
    format PIX and other tools read.

## How RI does it

- **Vulkan**: RI enables `VK_EXT_debug_utils` on every device's instance. It uses
  `vkSetDebugUtilsObjectNameEXT` for object names (a texture's name also goes to its
  whole-texture view, a descriptor heap's name to its pool and both descriptor sets, and an
  acceleration structure's name to its backing buffer) and `vkCmdBeginDebugUtilsLabelEXT` /
  `vkCmdEndDebugUtilsLabelEXT` for markers.
- **D3D12**: RI converts names from UTF-8 to UTF-16 and calls `ID3D12Object::SetName` (a
  pipeline's or work graph's name also goes to its root signature, and a descriptor heap's
  name to both its resource and sampler heaps). Texture views are descriptors on D3D12 rather
  than objects, so naming a `TextureView` does nothing. Markers are PIX events
  (`BeginEvent` / `EndEvent`).

## Rules and errors

- Calling `cmdEndMarker` when no marker region is open triggers a **programmer error** in
  validation builds: `cmdEndMarker: no marker region is open (P53)`.
- Leaving a marker region open when `cmdEnd` is called triggers a **programmer error** in
  validation builds:
  `cmdEnd: 1 marker region(s) left open; close each with cmdEndMarker (P53)`.

## Related decisions

- [P53](../design-notes/decisions.md#p53): debugging aids; names and markers always on.
- [P106](../design-notes/decisions.md#p106): names at creation; `setName` on the device thread.
- [Debugging](../concepts/debugging.md): crash diagnostics, shader printf and GPU-assisted
  validation in validation builds.
