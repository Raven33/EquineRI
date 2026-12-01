---
symbols: [RI::cmdBegin, RI::cmdEnd]
---

# RI::cmdBegin, RI::cmdEnd

## What it does

`RI::cmdBegin(cmd)` opens a [command list](commandList.md) for recording, and `RI::cmdEnd(cmd)`
closes it. Every `cmd*` recording call goes between the two, and only a closed list can be
[submitted](submit.md).

`cmdBegin` also clears the list's previous state: no descriptor heap, no pipeline, and no
root data are set, so set them again in each recording.

On Vulkan, `cmdEnd` also records a barrier from all GPU writes to the **host** (the CPU).
Once the submission's [timeline point](../concepts/timeline.md) is reached, mapped memory
therefore shows the GPU's writes, just as on D3D12 without a barrier
([P94](../design-notes/decisions.md#p94)). You never write a barrier to the CPU yourself.

## Signature

--8<-- "generated/signatures/RI.cmdBegin.md"

--8<-- "generated/signatures/RI.cmdEnd.md"

## Example

```cpp
--8<-- "snippets/ri/compute.cpp:record"
```

## The same in native code

=== "RI"

    ```cpp
    --8<-- "snippets/ri/compute.cpp:record"
    ```

=== "Vulkan"

    ```cpp
    --8<-- "snippets/vulkan/compute.cpp:cmd-begin"
    ```

    ```cpp
    --8<-- "snippets/vulkan/compute.cpp:cmd-end"
    ```

    What to watch for: `VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT` tells the driver that
    the command buffer is submitted once before being reset, which is always true for RI
    command lists. Without the host barrier, CPU reads of mapped memory after waiting on the
    timeline semaphore are not guaranteed to see the GPU's writes.

=== "D3D12"

    ```cpp
    --8<-- "snippets/d3d12/compute.cpp:cmd-begin"
    ```

    ```cpp
    --8<-- "snippets/d3d12/compute.cpp:cmd-end"
    ```

    What to watch for: D3D12 has no separate begin call. A new command list is created
    closed, `Reset` (with its command allocator) opens it for recording, and `Close` ends
    it.

## Rules and errors

- Begin only a list that is not being executed: if it was submitted, wait for its timeline
  point and call [`resetCommandList`](commandList.md) first.
- Record commands only between `cmdBegin` and `cmdEnd`, and submit only after `cmdEnd`.
- Call `cmdBegin` and `cmdEnd` on the [device thread](../concepts/threads.md).
- Close any open marker regions ([`cmdEndMarker`](debugging.md)) and rendering section
  ([`cmdEndRendering`](cmdBeginRendering.md)) before calling `cmdEnd`. In validation builds,
  leaving a marker region open (or an open rendering section on Vulkan), calling `cmdBegin` on
  a destroyed list, or calling from another thread reports a **programmer error**.
- A failing native call (for example, running out of memory while closing) reports through
  the [error channel](../concepts/error-channel.md).

## Related decisions

- [P34](../design-notes/decisions.md#p34): immediate recording.
- [P85](../design-notes/decisions.md#p85): recording functions carry the `cmd` prefix.
- [P94](../design-notes/decisions.md#p94): the host barrier in `cmdEnd` on Vulkan.
