---
symbols: [RI::createSwapchain, RI::destroySwapchain, RI::resizeSwapchain, RI::acquire, RI::present, RI::Swapchain, RI::SwapchainDesc, RI::surfaceFormats, RI::presentModeSupported, RI::screenStorageSupported, RI::SurfaceFormat, RI::ColorSpace, RI::PresentMode]
---

# RI::createSwapchain, RI::acquire, RI::present

## What it does

A **swapchain** shows rendered frames in a window ([P43](../design-notes/decisions.md#p43),
[P63](../design-notes/decisions.md#p63), [P64](../design-notes/decisions.md#p64)). RI creates
no window; you create the window yourself and pass its OS handles as an [`RI::Window`](Window.md)
(that page shows how to fill one from a GLFW window).

- `RI::surfaceFormats(device, window)` lists the `(format, color space)` pairs the window can
  show: `ColorSpace::eSrgb`, `ColorSpace::eHdr10` (PQ, typically `Format::eRGB10A2Unorm`), or
  `ColorSpace::eScRgb` (linear, typically `Format::eRGBA16Float`).
  `RI::presentModeSupported(device, window, mode)` reports whether a present mode is available:
  `PresentMode::eFifo` (vertical sync; always available), `PresentMode::eMailbox` (no tearing;
  the newest frame replaces any waiting frame), or `PresentMode::eImmediate` (may tear).
- `RI::createSwapchain(device, desc)` creates a swapchain for the window's size, format, and
  present mode; setting `desc.imageCount` to `0` lets RI choose a default count.
  `swapchain.width`, `swapchain.height`, and `swapchain.imageCount` report the actual dimensions
  and image count created.
- Each frame, `RI::acquire(device, swapchain)` returns the **screen texture** (an `RI::Texture`
  with usage `TextureUsage::eRenderTarget | TextureUsage::eCopyDst`, plus
  `TextureUsage::eStorage` if `desc.storage` is set), blocking if no image is free. Draw into
  it like any texture, submit your work to the graphics queue (`device.graphicsQueue`), and call
  `RI::present(queue, swapchain)`. You do not need to track an image index or copy from a
  separate render target.
- **Order:** call `acquire` before recording the commands that use the screen texture (they
  need the texture it returns), submit them after `acquire` and before `present`. `acquire`
  queues RI's own switch that waits for the image, and `present` queues the one that hands it
  back, so the queue's order puts your work between the two. Any write to the screen texture
  may be that work: a rendering section, a clear, a copy into it (`eCopyDst`), or shader writes
  when `desc.storage` is set. The screen texture cannot be read back: it has no `eCopySrc`.
- `RI::resizeSwapchain(device, swapchain, width, height)` waits for the GPU to finish pending
  work and recreates the swapchain images at the new size. You decide when to call it—for
  example, after the window changes size or after an out-of-date error is reported.
- `RI::destroySwapchain(device, swapchain)` waits for the GPU to finish pending work and destroys
  the swapchain.

**Swapchain images are not frames in flight** ([P43](../design-notes/decisions.md#p43)): how
many frames the CPU records ahead of the GPU is up to you, controlled with `RI::TimelinePoint`
waits; waiting on a single command list each frame is the simplest correct loop.

## Signature

--8<-- "generated/signatures/RI.createSwapchain.md"

--8<-- "generated/signatures/RI.acquire.md"

--8<-- "generated/signatures/RI.present.md"

--8<-- "generated/signatures/RI.resizeSwapchain.md"

--8<-- "generated/signatures/RI.SwapchainDesc.md"

--8<-- "generated/signatures/RI.surfaceFormats.md"

## Example

```cpp
--8<-- "snippets/ri/swapchain.cpp:create"
```

```cpp
--8<-- "snippets/ri/swapchain.cpp:frame"
```

## How RI does it

- **Vulkan**: creates a `VkSurfaceKHR` for the window system (Win32, Xlib, XCB, or Wayland) and
  a `VkSwapchainKHR`. RI hides the semaphores ([P63](../design-notes/decisions.md#p63)):
  `acquire` acquires an image and submits a prerecorded layout transition that waits on the
  acquire semaphore and moves the image from `VK_IMAGE_LAYOUT_UNDEFINED` to its resting layout;
  `present` submits a layout transition to `VK_IMAGE_LAYOUT_PRESENT_SRC_KHR` that signals the
  image's present semaphore, then calls `vkQueuePresentKHR`. Both internal submissions run in
  submission order on the graphics queue (before and after your work, respectively) and advance
  its timeline. The default image count is the surface's minimum plus one, clamped to the
  surface's supported range.
- **D3D12**: creates a flip-model DXGI swapchain (`DXGI_SWAP_EFFECT_FLIP_DISCARD`, 3 buffers by
  default). Back buffers rest in `D3D12_BARRIER_LAYOUT_COMMON` (which is also the present
  layout), so RI's layout transitions around rendering sections and clears leave them ready to
  present. `acquire` waits on the fence until the current back buffer's last frame is done;
  `present` calls `IDXGISwapChain::Present` and signals the fence. Neither submits a command
  list of its own. sRGB formats use a `UNORM` buffer with sRGB render-target views, as flip
  model requires. `PresentMode::eFifo` presents with sync interval 1, `PresentMode::eMailbox`
  with sync interval 0, and `PresentMode::eImmediate` with sync interval 0 and
  `DXGI_PRESENT_ALLOW_TEARING` when tearing is supported.

## Rules and errors

- **The screen texture's contents are undefined after `acquire`**: clear it or overwrite it
  completely before presenting.
- **Compute writes to the screen are not portable** ([P64](../design-notes/decisions.md#p64)):
  `RI::screenStorageSupported(device, window, format)` reports whether `desc.storage` (usage
  `TextureUsage::eStorage`) is supported. D3D12 never allows it, reporting
  `ErrorCategory::eUnsupported` if `desc.storage` is set. To write the screen from
  compute on every backend, write into a normal texture and [copy](copies.md) it into the
  screen texture.
- Call all swapchain functions on the [device thread](../concepts/threads.md) (the thread that
  called `createDevice`).
- Call `acquire` and `present` in pairs: calling `acquire` twice without `present`, or calling
  `present` without a matching `acquire`, reports `ErrorCategory::eProgrammerError`.
- Passing a format, color space, or present mode that the window does not support to
  `createSwapchain` reports `ErrorCategory::eUnsupported`; check `surfaceFormats` and
  `presentModeSupported` first.
- An out-of-date swapchain (for example, after the window changes) is reported on the
  [error channel](../concepts/error-channel.md) as `ErrorCategory::eSwapchainOutOfDate`; call
  `resizeSwapchain` to recreate it.
- D3D12 accepts `WindowSystem::eWin32` windows only, reporting `ErrorCategory::eUnsupported` for
  other window systems.

## Related decisions

- [P43](../design-notes/decisions.md#p43): windows and swapchains.
- [P63](../design-notes/decisions.md#p63): the D3D12 present model on both backends.
- [P64](../design-notes/decisions.md#p64): formats, color spaces, storage on the screen.
