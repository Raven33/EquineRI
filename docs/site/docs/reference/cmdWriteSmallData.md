---
symbols: [RI::cmdWriteSmallData, RI::kMaxSmallWriteSize]
---

# RI::cmdWriteSmallData

## What it does

`RI::cmdWriteSmallData(cmd, buffer, offset, data)` writes **a few values** into `buffer`
starting at byte offset `offset`, in order with the commands recorded around it. For
example, you can use it to reset a counter at the start of a frame, set a flag, or write a
handful of indices. The bytes are recorded **into the command list itself**, so no upload
buffer or shader is involved ([P107](../design-notes/decisions.md#p107)).

Use this command for small data only: `data.size()` must be a non-zero multiple of 4 and at
most `kMaxSmallWriteSize` (64) bytes per call. Larger data goes through an upload buffer and
[`cmdCopyBuffer`](cmdCopyBuffer.md).

The core `RI::cmdWriteSmallData` function takes a byte span (`std::span<const std::byte>`).
The typed helper,
[`RI::Helpers::cmdWriteSmallData(cmd, buffer, offset, value)`](../helpers/typed-commands.md),
accepts any type satisfying `SmallWriteValue` (trivially copyable, not a pointer or
`std::span`, and `sizeof(T)` a multiple of 4 up to 64 bytes) and checks those size and
alignment rules **at compile time**.

## Signature

--8<-- "generated/signatures/RI.cmdWriteSmallData.md"

## Example

```cpp
--8<-- "snippets/ri/copies.cpp:small-write"
```

## The same in native code

=== "RI"

    ```cpp
    --8<-- "snippets/ri/copies.cpp:small-write"
    ```

=== "Vulkan"

    ```cpp
    --8<-- "snippets/vulkan/copies.cpp:small-write"
    ```

    What to watch for: `vkCmdUpdateBuffer` is a transfer command that must be called outside
    render passes, with an offset and size that are multiples of 4 and at most 65,536 bytes.
    Vulkan copies the data into the command buffer when the command is recorded.

=== "D3D12"

    ```cpp
    --8<-- "snippets/d3d12/copies.cpp:small-write"
    ```

    What to watch for: `WriteBufferImmediate` takes one parameter per 32-bit value, each with
    its own GPU address, so the command list grows with every value. D3D12 allows it inside a
    render pass, but RI forbids `cmdWriteSmallData` inside a rendering section so the rule is
    the same on both backends.

## How RI does it

- **Vulkan**: calls `vkCmdUpdateBuffer` once with the byte span.
- **D3D12**: calls `WriteBufferImmediate` once, passing one parameter (destination GPU
  address and 32-bit value) per 4-byte word.

## Rules and errors

In validation builds, each of these is a **programmer error**:

- `buffer` must be created with `BufferUsage::eCopyDst`.
- `offset` and `data.size()` must be multiples of 4, and `data.size()` must not be zero.
- `data.size()` must be at most `kMaxSmallWriteSize` (64 bytes); exceeding it reports:
  `cmdWriteSmallData: 68 bytes is more than kMaxSmallWriteSize (64); write larger data
  through an upload buffer and cmdCopyBuffer (P107)`.
- The byte range `[offset, offset + data.size())` must fit inside `buffer`.
- `cmdWriteSmallData` must not be called inside a rendering section.

The typed helper turns the size and alignment rules on the value into compile-time
constraints; `BufferUsage::eCopyDst`, `offset`, the buffer range, and the rendering-section
rule are still checked at run time in validation builds.

For barriers, **a small write counts as a copy** (`Stage::eCopy`), like a buffer clear:
insert a [`cmdBarrier`](cmdBarrier.md) from `Stage::eCopy` after the write before shaders
read what it wrote (and into `Stage::eCopy` before the write if earlier GPU work wrote to
the same range).

## Related decisions

- [P107](../design-notes/decisions.md#p107): small writes and typed values in helpers.
- [P36](../design-notes/decisions.md#p36): coarse barriers by stage.
