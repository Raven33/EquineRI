---
symbols: [RI::cmdDispatch, RI::kMaxGroupsPerDimension]
---

# RI::cmdDispatch

## What it does

`RI::cmdDispatch(cmd, x, y, z)` records a command to run the current compute
[pipeline](cmdSetPipeline.md) on a 3D grid of `x * y * z` **thread groups**. Each group has the
thread count the shader declares with `[numthreads(...)]`, so the total number of threads is
`x * y * z` multiplied by that group size.

To cover `n` items with 64-thread groups, round up to `(n + 63) / 64` groups. Because rounding
up can launch extra threads past `n`, the shader checks its thread index against the item count
and returns early:

```hlsl
--8<-- "snippets/hlsl/doc_compute.hlsl:main"
```

Call `cmdDispatch` outside [rendering sections](../concepts/rendering.md), after setting the
descriptor heap, the compute pipeline, and the root data (if the shader declares any). If the
shader reads data that an earlier command wrote, place a [barrier](cmdBarrier.md) before the
dispatch.

## Signature

--8<-- "generated/signatures/RI.cmdDispatch.md"

## Example

```cpp
--8<-- "snippets/ri/compute.cpp:dispatch"
```

## The same in native code

=== "RI"

    ```cpp
    --8<-- "snippets/ri/compute.cpp:dispatch"
    ```

=== "Vulkan"

    ```cpp
    --8<-- "snippets/vulkan/compute.cpp:dispatch"
    ```

=== "D3D12"

    ```cpp
    --8<-- "snippets/d3d12/compute.cpp:dispatch"
    ```

## Rules and errors

- Each dimension (`x`, `y`, and `z`) is at most `RI::kMaxGroupsPerDimension` (65,535) groups on
  **every** backend ([P106](../design-notes/decisions.md#p106)). That matches D3D12's
  per-dimension limit, which Vulkan guarantees as a minimum. Although Vulkan GPUs often accept
  larger `x` counts, RI still rejects any dimension above 65,535 in validation builds so a
  program tested on Vulkan does not break on D3D12. Exceeding this limit reports a
  **programmer error**: `cmdDispatch: 65536 x 1 x 1 groups; each dimension is at most 65535 on
  every backend (kMaxGroupsPerDimension); fold the count into a grid (Helpers::groupGrid)`.
  To dispatch more than 65,535 groups, fold the count into rows with `RI::Helpers::groupGrid`
  ([groupGrid](../helpers/grid.md)).
- Indirect dispatches ([`cmdExecuteIndirect`](indirect.md)) must follow the same
  `kMaxGroupsPerDimension` limit; because their arguments live in a GPU buffer, RI cannot
  check them on the CPU.
- Call `cmdDispatch` on the device thread (the thread that called `createDevice`); validation
  builds report calls from other threads as a **programmer error**.
- Beyond the group count and thread checks, RI records the native dispatch command directly; the
  native validation layers report mistakes such as a missing pipeline or dispatching inside a
  rendering section.

## Related decisions

- [P34](../design-notes/decisions.md#p34): immediate recording.
- [P85](../design-notes/decisions.md#p85): the `cmd` prefix.
- [P106](../design-notes/decisions.md#p106): group counts, one rule on every backend.
