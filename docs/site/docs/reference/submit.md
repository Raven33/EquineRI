---
symbols: [RI::submit, RI::wait, RI::isReached, RI::TimelinePoint, RI::Queue]
---

# RI::submit, RI::wait, RI::isReached

## What it does

- `RI::submit(queue, cmd)` sends a closed [command list](commandList.md) (ended with
  [`cmdEnd`](cmdBegin.md)) to the GPU and returns immediately with a `TimelinePoint`: the
  value the queue's timeline reaches when the GPU finishes executing this list
  ([P20](../design-notes/decisions.md#p20)).
- `RI::wait(queue, point)` blocks the calling thread until `point` is reached.
- `RI::isReached(queue, point)` returns `true` if `point` has been reached and `false`
  otherwise, without blocking.

The queue is `device.graphicsQueue`, the only queue in this version
([P37](../design-notes/decisions.md#p37)). Timeline points on a queue only increase: each
`submit` call returns a larger `value` than the previous one, and reaching a point means
every earlier submission on that queue has finished too. A default-constructed point (`{0}`)
is always reached.

Timeline points tell you when you may read results, reuse a command list, overwrite a
descriptor, or destroy an object; see [Timeline points](../concepts/timeline.md).

## Signature

--8<-- "generated/signatures/RI.submit.md"

--8<-- "generated/signatures/RI.wait.md"

--8<-- "generated/signatures/RI.isReached.md"

--8<-- "generated/signatures/RI.TimelinePoint.md"

--8<-- "generated/signatures/RI.Queue.md"

## Example

```cpp
--8<-- "snippets/ri/compute.cpp:submit-wait"
```

```cpp
--8<-- "snippets/ri/compute.cpp:read-back"
```

Polling instead of blocking:

```cpp
--8<-- "snippets/ri/compute.cpp:poll"
```

## The same in native code

=== "RI"

    ```cpp
    --8<-- "snippets/ri/compute.cpp:submit-wait"
    ```

=== "Vulkan"

    ```cpp
    --8<-- "snippets/vulkan/compute.cpp:timeline"
    ```

    ```cpp
    --8<-- "snippets/vulkan/compute.cpp:submit"
    ```

    ```cpp
    --8<-- "snippets/vulkan/compute.cpp:wait"
    ```

    ```cpp
    --8<-- "snippets/vulkan/compute.cpp:is-reached"
    ```

    What to watch for: the signal value goes in the submission itself
    (`VkSemaphoreSubmitInfo` in synchronization2), and signaled values must strictly increase.

=== "D3D12"

    ```cpp
    --8<-- "snippets/d3d12/compute.cpp:timeline"
    ```

    ```cpp
    --8<-- "snippets/d3d12/compute.cpp:submit"
    ```

    ```cpp
    --8<-- "snippets/d3d12/compute.cpp:wait"
    ```

    ```cpp
    --8<-- "snippets/d3d12/compute.cpp:is-reached"
    ```

    What to watch for: `Signal` is a separate queue command after `ExecuteCommandLists`.
    `SetEventOnCompletion` with a null event blocks until the value is reached.

## Rules and errors

- Submit a command list only after [`cmdEnd`](cmdBegin.md), and only once per recording.
- Call `submit` on the [device thread](../concepts/threads.md) (the thread that called
  `createDevice`). `wait` and `isReached` may be called from any thread
  ([P106](../design-notes/decisions.md#p106)).
- In validation builds, submitting a destroyed command list or calling `submit` from
  another thread reports a **programmer error**.
- If the device is lost while submitting, waiting, or polling, the call reports a
  **device lost** error through the [error channel](../concepts/error-channel.md).
- `wait` has no timeout in this version.

## Related decisions

- [P20](../design-notes/decisions.md#p20): per-queue timeline points; no frame concept.
- [P37](../design-notes/decisions.md#p37): one graphics queue in v1.
- [P56](../design-notes/decisions.md#p56): lists are reused after their point.
- [P94](../design-notes/decisions.md#p94): submission (7).
- [P106](../design-notes/decisions.md#p106): `wait` and `isReached` on any thread; `submit`
  on the device thread.
