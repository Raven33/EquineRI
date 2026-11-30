---
symbols: [RI::reportError, RI::toString, RI::ErrorCategory]
---

# The error channel

## What it is

Every failure inside RI goes to **one function**, `RI::reportError`, with a **category**
(`RI::ErrorCategory`) that says what kind of failure occurred. What happens next (the
*policy*) is decided in one place, `src/RI/Error.cpp`, and nowhere else
([P57](../design-notes/decisions.md#p57), [P90](../design-notes/decisions.md#p90)).

Why one channel? The error model is deliberately not decided yet: abort, exceptions, status
codes, or a user callback are all possible, and they may differ per category. Keeping every
failure site on one function means changing the model later touches one file, not every
function in RI.

## The categories

--8<-- "generated/signatures/RI.ErrorCategory.md"

`RI::toString(category)` returns the name printed in messages:

| Category | Printed as | Typical cause |
|---|---|---|
| `eProgrammerError` | `programmer error` | You broke an RI rule: for example, passing a GPU that `listGpus` did not return, destroying a device twice, or triggering a validation-layer error. |
| `eUnsupported` | `unsupported` | The GPU, driver, or backend lacks a required feature: for example, a Vulkan loader older than 1.3 or a missing validation layer in a validation build ([P11](../design-notes/decisions.md#p11)). |
| `eDeviceLost` | `device lost` | The GPU stopped responding or was removed. |
| `eOutOfMemory` | `out of memory` | A GPU or CPU allocation failed. |
| `eSwapchainOutOfDate` | `swapchain out of date` | The window changed and the swapchain must be recreated. |

## Today's policy: print and abort

For now, **every category prints a message to standard error and aborts the program**. The
message names the category, the failure, and the source location that reported it:

```text
[EquineRI] programmer error: the GPU 'Nonexistent GPU' is not available; pass a GPU returned by listGpus()
  at <RI source file>:<line> (<RI function>)
```

Because the policy never returns, `reportError` is declared `[[noreturn]]`:

--8<-- "generated/signatures/RI.reportError.md"

Because `where` defaults to `std::source_location::current()`, it is filled in
automatically at the call site inside RI. As a result, the printed location points to the
RI function that failed (or its internal check), not to your own code. Run under a debugger
to see your own frame in the call stack.

!!! note "Still open"
    The per-category policy is left open on purpose: it will be settled by using the API.
    Proposals on record are to keep aborting for programmer errors, unsupported features,
    and device loss, and to return a status for swapchain recreation, allocation failure,
    and pipeline creation (for shader hot reload). Signatures may change when that happens.
    <!-- internal -->
    It is open question X1 of the [decision log](../design-notes/decisions.md).
    <!-- /internal -->

## Where errors come from

1. **RI's own checks.** For example, calling `createDevice` with a GPU that is not
   available, or calling `destroyDevice` on a device that was already destroyed, reports a
   programmer error.
2. **Native results.** When a Vulkan (`VkResult`) or D3D12 (`HRESULT`) call fails, RI maps
   its result code to a category:

    | Native result | Category |
    |---|---|
    | `VK_ERROR_OUT_OF_HOST_MEMORY`, `VK_ERROR_OUT_OF_DEVICE_MEMORY`, `VK_ERROR_OUT_OF_POOL_MEMORY`, `VK_ERROR_FRAGMENTED_POOL`, `VK_ERROR_FRAGMENTATION`; `E_OUTOFMEMORY` | out of memory |
    | `VK_ERROR_DEVICE_LOST`; `DXGI_ERROR_DEVICE_REMOVED`, `DXGI_ERROR_DEVICE_HUNG`, `DXGI_ERROR_DEVICE_RESET`, `DXGI_ERROR_DRIVER_INTERNAL_ERROR` | device lost |
    | `VK_ERROR_OUT_OF_DATE_KHR` | swapchain out of date |
    | `VK_ERROR_INITIALIZATION_FAILED`, `VK_ERROR_LAYER_NOT_PRESENT`, `VK_ERROR_EXTENSION_NOT_PRESENT`, `VK_ERROR_FEATURE_NOT_PRESENT`, `VK_ERROR_INCOMPATIBLE_DRIVER`, `VK_ERROR_FORMAT_NOT_SUPPORTED`; `DXGI_ERROR_UNSUPPORTED`, `DXGI_ERROR_SDK_COMPONENT_MISSING`, `E_NOTIMPL` | unsupported |
    | anything else | programmer error |

    The message names the native call, its result, and its numeric code, for example
    `vkCreateDevice failed: VK_ERROR_FEATURE_NOT_PRESENT (-8)`.

3. **Validation messages.** In validation builds, validation errors from the Vulkan
   validation layer and error or corruption messages from the D3D12 debug layer become
   programmer errors. Warnings (and non-validation Vulkan messages, such as loader errors)
   are only printed to standard error. See [Validation](validation.md).

## Using the channel in your own helpers

`RI::reportError` is public. A helper you write on top of RI can report failures through
the same channel, so one policy covers both RI and your own code:

```cpp
--8<-- "snippets/ri/errors.cpp:report-error"
```

## How native APIs report errors

Without RI, each API has its own way, and checking every result is up to you.

=== "RI"

    ```cpp
    --8<-- "snippets/ri/errors.cpp:report-error"
    ```

=== "Vulkan"

    ```cpp
    --8<-- "snippets/vulkan/errors.cpp:check-result"
    ```

    ```cpp
    --8<-- "snippets/vulkan/errors.cpp:messenger"
    ```

=== "D3D12"

    ```cpp
    --8<-- "snippets/d3d12/errors.cpp:check-hresult"
    ```

    ```cpp
    --8<-- "snippets/d3d12/errors.cpp:info-queue"
    ```

## Related decisions

- [P57](../design-notes/decisions.md#p57): one central channel with categories; the policy
  lives in one place.
- [P90](../design-notes/decisions.md#p90): the channel is `RI::reportError` in
  `src/RI/Error.{hpp,cpp}`; today's policy prints and aborts.
- [P11](../design-notes/decisions.md#p11): a feature missing on one backend or GPU fails
  with a clear error.
- [P91](../design-notes/decisions.md#p91): RI's own validation checks report as programmer
  errors.
