---
symbols: [RI::createCommandList, RI::destroyCommandList, RI::resetCommandList, RI::CommandList]
---

# RI::createCommandList, RI::destroyCommandList, RI::resetCommandList

## What it does

A **command list** records GPU work such as copies, draws, dispatches, and barriers. Each
recording call writes its native command immediately ([P34](../design-notes/decisions.md#p34)),
and nothing executes on the GPU until you [`submit`](submit.md) the list.

- `RI::createCommandList(device, name)` creates an empty command list with **its own native
  command memory** (a Vulkan command pool or a D3D12 command allocator)
  ([P56](../design-notes/decisions.md#p56)). The optional `name` labels the list in GPU
  debuggers and validation messages.
- `RI::resetCommandList(cmd)` discards the recorded commands so the list can be recorded
  again. Call it only after the list's last submission has finished (its
  [timeline point](../concepts/timeline.md) is reached).
- `RI::destroyCommandList(device, cmd)` destroys the command list and its native command
  memory, and resets `cmd` to `{}`. Call it only after the list's last submission has
  finished.

A typical command list lifecycle is: create the list once, then repeat
[`cmdBegin`](cmdBegin.md), record commands, `cmdEnd`, `submit` once, wait for its timeline
point, and `resetCommandList`.

A `CommandList` is a handle plus the list's **recording state** (the current pipeline, its root
data size, the open rendering section, the heap), held by value. Pass it by reference; do not
copy it while it records, since commands recorded through one copy would not update the other's
state. Several lists may be open at once on the device thread: each records on its own, and
their work runs in the order they are submitted.

## Signature

--8<-- "generated/signatures/RI.createCommandList.md"

--8<-- "generated/signatures/RI.destroyCommandList.md"

--8<-- "generated/signatures/RI.resetCommandList.md"

--8<-- "generated/signatures/RI.CommandList.md"

## Example

```cpp
--8<-- "snippets/ri/compute.cpp:create-command-list"
```

Recording it again after its point is reached:

```cpp
--8<-- "snippets/ri/compute.cpp:reuse"
```

## The same in native code

=== "RI"

    ```cpp
    --8<-- "snippets/ri/compute.cpp:create-command-list"
    ```

=== "Vulkan"

    ```cpp
    --8<-- "snippets/vulkan/compute.cpp:create-command-list"
    ```

    ```cpp
    --8<-- "snippets/vulkan/compute.cpp:reset"
    ```

    What to watch for: command buffers are allocated from pools, and resetting a pool resets
    all of its buffers. One pool per list keeps lists independent.

=== "D3D12"

    ```cpp
    --8<-- "snippets/d3d12/compute.cpp:create-command-list"
    ```

    ```cpp
    --8<-- "snippets/d3d12/compute.cpp:reset"
    ```

    What to watch for: the allocator owns the memory, and the list records into it. Resetting
    the allocator while the GPU is still executing the list is undefined behaviour.

## Rules and errors

- Reset or destroy a list only after its last submission's timeline point is reached. In
  validation builds, calling `resetCommandList` or `destroyCommandList` earlier reports a
  **programmer error** (for example: `resetting a command list the GPU may still be executing:
  wait for its timeline point (value 3) first; the queue has reached 2`).
- Calling `resetCommandList`, `destroyCommandList`, or `cmdBegin` on an already-destroyed
  command list reports a **programmer error** in validation builds.
- A recorded list is submitted **once**; there is no resubmission in this version
  ([P63](../design-notes/decisions.md#p63)).
- Create, record, reset, and destroy command lists on the [device thread](../concepts/threads.md)
  (the thread that called `createDevice`), because RI objects are not thread-safe
  ([P56](../design-notes/decisions.md#p56), [P106](../design-notes/decisions.md#p106)).
  Calling any of these functions from another thread reports a **programmer error** in
  validation builds.
- `cmdBegin` clears the list's bound state (descriptor heap, pipeline, and root data), so
  set them again in each recording.

## Related decisions

- [P34](../design-notes/decisions.md#p34): immediate recording.
- [P56](../design-notes/decisions.md#p56): user-owned lists, reused after their point; one
  thread.
- [P63](../design-notes/decisions.md#p63): submit once, then reset.
- [P20](../design-notes/decisions.md#p20): timeline points.
