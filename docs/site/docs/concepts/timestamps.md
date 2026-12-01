# Timestamps

## Measuring GPU time

The CPU cannot time GPU work with its own clock: the GPU runs later, and in parallel. Instead,
the GPU writes **timestamps**, counter values taken as it reaches points in a command list. The
difference between two timestamps, divided by the counter's frequency, is the GPU time between
them ([P51](../design-notes/decisions.md#p51)).

Timestamps are **queries** kept in a **query pool** that you create with
[`createQueryPool`](../reference/queryPool.md) (`QueryType::eTimestamp`). Measuring a range
of GPU work takes four steps:

1. **Write** a timestamp into a query in the pool before and after the work you want to
   measure ([`cmdWriteTimestamp`](../reference/timestamps.md)).
2. **Resolve** the queries into a buffer (`BufferUsage::eCopyDst`), writing one 64-bit value
   per query ([`cmdResolveQueries`](../reference/timestamps.md)).
3. After the submission's [timeline point](timeline.md) is reached, **read** the values from
   the mapped `MemoryKind::eReadback` buffer and divide the tick difference by
   `device.limits.timestampFrequency` to get seconds.
4. **Reset** the queries before writing to them again ([`resetQueries`](../reference/queryPool.md)).

```cpp
--8<-- "snippets/ri/textures.cpp:create-query-pool"
```

```cpp
--8<-- "snippets/ri/textures.cpp:write-timestamp-begin"
```

```cpp
--8<-- "snippets/ri/textures.cpp:write-timestamp-end"
```

```cpp
--8<-- "snippets/ri/textures.cpp:read-timestamps"
```

## What a timestamp measures

A timestamp is written when **every earlier command** in the queue has finished. The difference
between two timestamps is therefore the time the GPU took to finish the work between them,
including any wait at a barrier. Work that overlaps the measured range from outside it is
counted too: GPU time is wall time on the GPU, not "the cost of these commands alone".

Only differences are meaningful. Absolute values start at an arbitrary point and may wrap.

## Resets

A query must be reset before it is written to again ([P71](../design-notes/decisions.md#p71)):

- A newly created pool starts in the reset state, so its queries can be written immediately.
- After the submission's timeline point is reached and you have read the results, call
  `resetQueries(device, pool, first, count)`. This is a CPU call with no GPU cost, and it
  does nothing on D3D12 because D3D12 queries do not need resets.
- To reuse queries within the same command list, call `cmdResetQueries` outside rendering
  sections to record the reset into the command list.

Resolving never resets queries, so a range can be resolved again until it is reset.

## The frequency

`device.limits.timestampFrequency` is the number of timestamp ticks per second. Vulkan
reports a period (`timestampPeriod`, in nanoseconds per tick) and RI converts it to a
frequency; D3D12 reports the queue's frequency directly. Because RI v1 has only one queue
(the graphics queue), the frequency is stored on `device.limits`
([P71](../design-notes/decisions.md#p71)).

## Other queries and the profiler

Occlusion and counter queries also use `QueryPool` (with one `QueryType` per pool): see
[queries](../reference/queries.md). The [profiler helper](../helpers/profiler.md) measures
named, nested scopes with timestamps ([P51](../design-notes/decisions.md#p51)).

## Related decisions

- [P51](../design-notes/decisions.md#p51): query pools, writes, resolves, the frequency.
- [P71](../design-notes/decisions.md#p71): resets, 64-bit results, the frequency per device.
- [P20](../design-notes/decisions.md#p20): reading results after the timeline point.
