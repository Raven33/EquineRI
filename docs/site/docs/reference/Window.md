---
symbols: [RI::Window, RI::WindowSystem]
---

# RI::Window

## What it is

`RI::Window` describes a window as the operating system knows it: plain OS handles, never a
native graphics object. RI creates no windows and ships no window library
([P43](../design-notes/decisions.md#p43), [P109](../design-notes/decisions.md#p109)). You
create the window with the library of your choice and fill in this struct;
[`createSwapchain`](swapchain.md) and the swapchain query functions (`surfaceFormats`,
`presentModeSupported`, `screenStorageSupported`) take it to inspect or present to the window.

| `system` | `display` | `handle` | `id` |
|---|---|---|---|
| `WindowSystem::eWin32` | `HINSTANCE` | `HWND` | unused |
| `WindowSystem::eXlib` | `Display*` | unused | the X11 `Window` |
| `WindowSystem::eXcb` | `xcb_connection_t*` | unused | the `xcb_window_t` |
| `WindowSystem::eWayland` | `wl_display*` | `wl_surface*` | unused |

Pointer-sized handles (`HWND`, `wl_surface*`) go in `handle`; integer window IDs (X11 `Window`,
`xcb_window_t`) go in `id` (`uint64`) so no pointer cast is needed.

## Signature

--8<-- "generated/signatures/RI.Window.md"

--8<-- "generated/signatures/RI.WindowSystem.md"

## Example

```cpp
// Win32: the window you created with CreateWindowExW.
const RI::Window window{
    .system = RI::WindowSystem::eWin32,
    .display = GetModuleHandleW(nullptr),
    .handle = hwnd,
};
```

### From a GLFW window

To wrap a GLFW window, include `glfw3native.h` and read the OS handles shown below. Create the
GLFW window with `GLFW_CLIENT_API` set to `GLFW_NO_API` so GLFW does not create a graphics
context—RI talks to the GPU directly. RI's own tests and examples use this code, but GLFW is
not part of RI.

```cpp
--8<-- "snippets/ri/swapchain.cpp:glfw"
```

Another window library (such as SDL, Qt, or your own Win32 code) fills the same fields from its
native handles.

## Rules / errors

- The handles must stay valid while a swapchain uses them.
- On D3D12, only `WindowSystem::eWin32` with a non-null `handle` (`HWND`) is supported; other
  window systems or a null `handle` report `ErrorCategory::eUnsupported`.
- On Vulkan, all four `WindowSystem` values are supported if the Vulkan loader provides the
  corresponding surface creation function; otherwise `createSwapchain` reports
  `ErrorCategory::eUnsupported`.

## Related decisions

- [P43](../design-notes/decisions.md#p43): RI creates no windows; it takes native window handles
  to create a swapchain.
- [P109](../design-notes/decisions.md#p109): RI ships no window helper; GLFW is used only in RI's
  own tests and examples.
- [P84](../design-notes/decisions.md#p84): portable headers contain no native graphics types.
