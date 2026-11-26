---
symbols: [RI::cmdWriteTimestamp, RI::cmdResetQueries, RI::cmdResolveQueries]
---

# RI::cmdWriteTimestamp, RI::cmdResolveQueries, RI::cmdResetQueries

## What it does

These three functions record timestamp and query operations into a command list (see
[Timestamps](../concepts/timestamps.md), [P51](../design-notes/decisions.md#p51),
[P71](../design-notes/decisions.md#p71)):

- `RI::cmdWriteTimestamp(cmd, pool, index)` writes the GPU's tick count into query `index`
  of a `QueryType::eTimestamp` pool once every earlier command has finished. It is allowed
  both inside and outside rendering sections.
- `RI::cmdResolveQueries(cmd, pool, first, count, buffer, offset)` copies `count` query
  results starting at `first` into `buffer` at byte offset `offset`: one 64-bit value per
  query for timestamps and occlusion, and
  [`pipelineStatisticsLayout(device, pool.type).size`](queries.md) bytes per query for
  statistics and counter types. It waits on the GPU for the queries to be written and never
  resets them.
- `RI::cmdResetQueries(cmd, pool, first, count)` resets `count` queries starting at `first`
  in the command list so they can be written again later in the same list (a no-op on
  D3D12, where queries need no reset). Most programs reset on the CPU instead, with
  [`resetQueries`](queryPool.md), after reading the results.

To read the results on the CPU, resolve into a buffer backed by `MemoryKind::eReadback`
memory, wait until the submission reaches its [timeline point](../concepts/timeline.md), and
divide tick differences by `device.limits.timestampFrequency`
([`DeviceLimits`](DeviceLimits.md)) to convert ticks to seconds.

## Signature

--8<-- "generated/signatures/RI.cmdWriteTimestamp.md"

--8<-- "generated/signatures/RI.cmdResolveQueries.md"

--8<-- "generated/signatures/RI.cmdResetQueries.md"

## Example

```cpp
--8<-- "snippets/ri/textures.cpp:write-timestamp-begin"
```

```cpp
--8<-- "snippets/ri/textures.cpp:write-timestamp-end"
```

```cpp
--8<-- "snippets/ri/textures.cpp:read-timestamps"
```

Resetting in a command list:

```cpp
--8<-- "snippets/ri/textures.cpp:reset-in-list"
```

## The same in native code

=== "RI"

    ```cpp
    --8<-- "snippets/ri/textures.cpp:write-timestamp-end"
    ```

=== "Vulkan"

    ```cpp
    --8<-- "snippets/vulkan/textures.cpp:write-timestamp-begin"
    ```

    ```cpp
    --8<-- "snippets/vulkan/textures.cpp:write-timestamp-end"
    ```

    ```cpp
    --8<-- "snippets/vulkan/textures.cpp:read-timestamps"
    ```

    What to watch for: `vkCmdWriteTimestamp2` takes a pipeline stage;
    `VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT` waits for all earlier work.
    `vkCmdCopyQueryPoolResults` needs `VK_QUERY_RESULT_64_BIT` (otherwise results are 32-bit)
    and `VK_QUERY_RESULT_WAIT_BIT` (otherwise unfinished queries are skipped). Because the copy
    is a transfer write, you must make it visible to the CPU with a memory barrier to
    `VK_PIPELINE_STAGE_2_HOST_BIT` (RI's `cmdEnd` inserts this barrier for you).

=== "D3D12"

    ```cpp
    --8<-- "snippets/d3d12/textures.cpp:write-timestamp-begin"
    ```

    ```cpp
    --8<-- "snippets/d3d12/textures.cpp:write-timestamp-end"
    ```

    ```cpp
    --8<-- "snippets/d3d12/textures.cpp:read-timestamps"
    ```

    What to watch for: a timestamp is recorded with `EndQuery` and no matching `BeginQuery`.
    `ResolveQueryData` writes 64-bit values, and the destination buffer offset must be a
    multiple of 8.

## Rules and errors

- `cmdWriteTimestamp`: `pool` must have type `QueryType::eTimestamp`, and `index` must be
  less than `pool.count` (**programmer error** in validation builds on both backends).
- `cmdResolveQueries`: `buffer` must have `BufferUsage::eCopyDst` (**programmer error** in
  all builds on both backends). `offset` must be a multiple of 8, `buffer` must have at
  least `count * stride` bytes available from `offset` (where `stride` is 8 bytes for
  timestamps and occlusion, or `pipelineStatisticsLayout(device, pool.type).size` bytes for
  counter types), and `first + count` must be at most `pool.count` (**programmer error** in
  validation builds on both backends).
- `cmdResetQueries`: `first + count` must be at most `pool.count` (**programmer error** in
  validation builds on Vulkan; on D3D12 `cmdResetQueries` is a no-op).
- `cmdResolveQueries` and `cmdResetQueries` are not allowed inside rendering sections
  (**programmer error** in validation builds on both backends for `cmdResolveQueries`, and on
  Vulkan for `cmdResetQueries`).
- A query must be reset between two writes on Vulkan (D3D12 needs no reset, and
  `cmdResetQueries` and `resetQueries` do nothing there).
- No barrier is needed between `cmdWriteTimestamp` and `cmdResolveQueries`, nor before the
  CPU reads the buffer after the timeline point (`cmdEnd` makes GPU writes visible to the
  CPU).

## Related decisions

- [P51](../design-notes/decisions.md#p51): queries, resolve into a user buffer.
- [P71](../design-notes/decisions.md#p71): resets, 64-bit results, resolve never resets.
- [P94](../design-notes/decisions.md#p94): `cmdEnd` makes GPU writes visible to the CPU.
