---
symbols: [RI::createQueryPool, RI::destroyQueryPool, RI::resetQueries, RI::QueryPool, RI::QueryPoolDesc, RI::QueryType]
---

# RI::createQueryPool, RI::destroyQueryPool, RI::resetQueries

## What it does

A **query pool** holds `desc.count` queries of a single `QueryType` that command lists can
write into ([P51](../design-notes/decisions.md#p51)):

- `QueryType::eTimestamp`: stores one 64-bit GPU tick count per query (see
  [Timestamps](../concepts/timestamps.md)).
- `QueryType::eOcclusion`: stores one 64-bit count of samples that passed the depth and
  stencil tests.
- `QueryType::ePipelineStatistics`: stores pipeline counter values for classic
  vertex-shader draws and compute dispatches.
- `QueryType::eMeshPipelineStatistics`: stores pixel-shader and compute invocation counts,
  which are allowed around mesh draws where Vulkan forbids `ePipelineStatistics`
  ([P105](../design-notes/decisions.md#p105)).
- `QueryType::eMeshPrimitives`: counts the primitives output by mesh shaders. On GPUs that
  cannot count mesh primitives, `RI::createQueryPool` reports an **unsupported** error.

Occlusion and counter queries (`eOcclusion`, `ePipelineStatistics`,
`eMeshPipelineStatistics`, and `eMeshPrimitives`) are recorded with
[`cmdBeginQuery` / `cmdEndQuery`](queries.md). Counter query results are laid out according
to [`pipelineStatisticsLayout(device, type)`](queries.md).

Use these functions to manage a pool's lifetime and reset state:

- `RI::createQueryPool(device, desc)` creates a pool whose queries are already **reset**, so
  every query can be written immediately without an initial reset.
- `RI::resetQueries(device, pool, first, count)` resets queries `first` through
  `first + count - 1` **on the CPU** after their results have been read. It submits no GPU
  work, and it does nothing on D3D12 because D3D12 queries do not need to be reset
  ([P71](../design-notes/decisions.md#p71)).
- `RI::destroyQueryPool(device, pool)` destroys the pool.

To record and read queries, write timestamps with [`cmdWriteTimestamp`](timestamps.md),
copy query results to a buffer with [`cmdResolveQueries`](timestamps.md), and reset queries
inside a command list with [`cmdResetQueries`](timestamps.md).

## Signature

--8<-- "generated/signatures/RI.createQueryPool.md"

--8<-- "generated/signatures/RI.destroyQueryPool.md"

--8<-- "generated/signatures/RI.resetQueries.md"

--8<-- "generated/signatures/RI.QueryPool.md"

--8<-- "generated/signatures/RI.QueryPoolDesc.md"

--8<-- "generated/signatures/RI.QueryType.md"

## Example

```cpp
--8<-- "snippets/ri/textures.cpp:create-query-pool"
```

```cpp
--8<-- "snippets/ri/textures.cpp:read-timestamps"
```

## The same in native code

=== "RI"

    ```cpp
    --8<-- "snippets/ri/textures.cpp:create-query-pool"
    ```

=== "Vulkan"

    ```cpp
    --8<-- "snippets/vulkan/textures.cpp:create-query-pool"
    ```

    What to watch for: a new Vulkan query pool is **not** reset on creation, so you must reset
    its queries before their first use (`vkResetQueryPool` from the CPU requires
    `hostQueryReset`, which is core in Vulkan 1.2 and required by RI). Writing to a query
    twice without a reset in between is invalid.

=== "D3D12"

    ```cpp
    --8<-- "snippets/d3d12/textures.cpp:create-query-pool"
    ```

    What to watch for: a query heap needs no reset. The timestamp frequency belongs to the
    queue (`GetTimestampFrequency`).

## Rules and errors

- Reset queries only after the GPU is done with them (after the
  [timeline point](../concepts/timeline.md) of the submission that wrote or resolved them).
- In `RI::resetQueries`, `first` and `count` must stay within the pool (`first + count <= pool.count`).
  On Vulkan, an out-of-range slice reports a **programmer error** in validation builds.
- `RI::createQueryPool` with `QueryType::eMeshPrimitives` reports an **unsupported** error if
  the GPU cannot count mesh primitives.
- Destroy a pool only after the GPU has finished using it. `QueryPool` is a thin handle
  value: copies refer to the same underlying pool ([P81](../design-notes/decisions.md#p81)),
  and destroying one invalidates all copies.
- Occlusion and counter queries (`eOcclusion`, `ePipelineStatistics`,
  `eMeshPipelineStatistics`, and `eMeshPrimitives`) are written with `cmdBeginQuery` and
  `cmdEndQuery` ([queries](queries.md)).

## Related decisions

- [P51](../design-notes/decisions.md#p51): user-created query pools.
- [P71](../design-notes/decisions.md#p71): created reset; CPU reset after reading; no GPU
  auto-reset.
