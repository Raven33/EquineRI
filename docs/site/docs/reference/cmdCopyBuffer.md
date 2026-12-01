---
symbols: [RI::cmdCopyBuffer]
---

# RI::cmdCopyBuffer

## What it does

`RI::cmdCopyBuffer(cmd, src, srcOffset, dst, dstOffset, size)` records a command on `cmd` to
copy `size` bytes from `src` (starting at byte offset `srcOffset`) to `dst` (starting at
byte offset `dstOffset`). The GPU performs the copy when the command list runs
([P47](../design-notes/decisions.md#p47)).

Copies move data between [memory kinds](../concepts/memory.md):

- **Upload**: write into a buffer in `MemoryKind::eUpload` memory from the CPU (through
  `buffer.mapped`), record `cmdCopyBuffer` to copy the data into a buffer in
  `MemoryKind::eGPU` memory, and submit the command list.
- **Readback**: record `cmdCopyBuffer` to copy from `MemoryKind::eGPU` memory into a buffer
  in `MemoryKind::eReadback` memory, submit the command list, wait for its
  [timeline point](../concepts/timeline.md) to complete, and then read the data on the CPU.

The source buffer must be created with `BufferUsage::eCopySrc`, and the destination buffer
with `BufferUsage::eCopyDst`.

## Signature

--8<-- "generated/signatures/RI.cmdCopyBuffer.md"

## Example

```cpp
--8<-- "snippets/ri/compute.cpp:copy-in"
```

For synchronization, `cmdCopyBuffer` counts as `Stage::eCopy`: put a
[barrier](cmdBarrier.md) between an earlier command that writes `src` and the copy, and
between the copy and a later command that reads or writes `dst`.

```cpp
--8<-- "snippets/ri/compute.cpp:record"
```

## The same in native code

=== "RI"

    ```cpp
    --8<-- "snippets/ri/compute.cpp:copy-in"
    ```

=== "Vulkan"

    ```cpp
    --8<-- "snippets/vulkan/compute.cpp:copy-in"
    ```

    ```cpp
    --8<-- "snippets/vulkan/compute.cpp:copy-out"
    ```

    What to watch for: `vkCmdCopyBuffer` takes the source buffer before the destination buffer,
    and accepts an array of `VkBufferCopy` regions so one call can copy several ranges.

=== "D3D12"

    ```cpp
    --8<-- "snippets/d3d12/compute.cpp:copy-in"
    ```

    ```cpp
    --8<-- "snippets/d3d12/compute.cpp:copy-out"
    ```

    What to watch for: `ID3D12GraphicsCommandList::CopyBufferRegion` takes the **destination
    buffer and offset first**, before the source.

## Rules and errors

- Call `cmdCopyBuffer` outside rendering sections, on the [device thread](../concepts/threads.md).
  Validation builds report calls from other threads as a **programmer error**, and the native
  validation layers report copies inside a rendering section.
- Both byte ranges (`srcOffset + size` in `src`, `dstOffset + size` in `dst`) must lie inside
  their buffers, and must not overlap if `src` and `dst` are the same buffer. The native
  validation layers report violations.
- In validation builds, passing a destroyed, uninitialized, or foreign-device buffer is a
  **programmer error** (`ErrorCategory::eProgrammerError`).
- For copies between buffers and textures (and the staging-layout query), see
  [`cmdCopyBufferToTexture`, `cmdCopyTextureToBuffer`, and `copyLayout`](copies.md)
  ([P47](../design-notes/decisions.md#p47)).

## Related decisions

- [P47](../design-notes/decisions.md#p47): recorded copy commands; upload and readback as user
  steps.
- [P36](../design-notes/decisions.md#p36): explicit barriers.
