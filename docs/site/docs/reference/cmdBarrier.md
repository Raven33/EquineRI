---
symbols: [RI::cmdBarrier, RI::Stage]
---

# RI::cmdBarrier

## What it does

`RI::cmdBarrier(cmd, before, after)` ensures that **every write** made by the `before` stages in
earlier commands finishes and becomes visible to **every access** by the `after` stages in
later commands ([P36](../design-notes/decisions.md#p36), [P94](../design-notes/decisions.md#p94)).
Each stage mask can combine multiple `Stage` values with `|`.

Use it between a command that writes memory and a later command that reads or writes the same
memory—for example, between a copy and a dispatch that reads the copied data, between a
dispatch and a copy of its output, between two dispatches where the second reads what the first
wrote, or between a rendering section and a shader that samples its result.
[Barriers](../concepts/barriers.md) explains why barriers exist and why RI uses coarse
stage-to-stage barriers.

| `Stage` | Covers |
|---|---|
| `eCopy` | copies, small writes (`cmdWriteSmallData`), and clears |
| `eCompute` | compute shaders |
| `eIndirect` | reading indirect arguments ([`cmdExecuteIndirect`](indirect.md)) |
| `eVertex` | index-buffer reads; vertex, hull, domain, geometry, task, and mesh shaders |
| `ePixel` | pixel shaders |
| `eRenderTarget` | color attachment reads and writes |
| `eDepthStencil` | depth and stencil tests and writes |
| `eAccelerationStructure` | acceleration structure builds and updates (requires `DeviceLimits::rayTracing`) |
| `eAll` | every stage |

A barrier names no resource and changes no image layout: textures stay in their resting layout
between operations ([Image layouts are RI's business](../concepts/layouts.md)).

## Signature

--8<-- "generated/signatures/RI.cmdBarrier.md"

--8<-- "generated/signatures/RI.Stage.md"

## Example

```cpp
--8<-- "snippets/ri/compute.cpp:barrier-copy-compute"
```

```cpp
--8<-- "snippets/ri/compute.cpp:barrier-compute-copy"
```

After a rendering section, before shaders sample what it wrote:

```cpp
--8<-- "snippets/ri/textures.cpp:barrier-render-sample"
```

## The same in native code

=== "RI"

    ```cpp
    --8<-- "snippets/ri/compute.cpp:barrier-copy-compute"
    ```

=== "Vulkan"

    ```cpp
    --8<-- "snippets/vulkan/compute.cpp:barrier-function"
    ```

    ```cpp
    --8<-- "snippets/vulkan/compute.cpp:barrier-copy-compute"
    ```

    What to watch for: a global `VkMemoryBarrier2` (synchronization2) needs no buffer or
    image. Stage *and* access masks both matter: the stages order the work, the accesses make
    the memory visible.

=== "D3D12"

    ```cpp
    --8<-- "snippets/d3d12/compute.cpp:barrier-function"
    ```

    ```cpp
    --8<-- "snippets/d3d12/compute.cpp:barrier-copy-compute"
    ```

    What to watch for: enhanced barriers (`D3D12_GLOBAL_BARRIER`) replace resource-state
    transitions for buffers; the sync and access values must be compatible with each other.

## Rules and errors

- Two reads never need a barrier between them.
- Do not call `cmdBarrier` inside a rendering section: end the section with `cmdEndRendering`,
  place the barrier, and begin the next section.
- Attachment stages (`Stage::eRenderTarget`, `Stage::eDepthStencil`): on D3D12, global barriers
  cannot name attachment accesses, so these stages add nothing and a barrier with only
  attachment stages on either side records nothing; RI's layout switch back to rest at
  `cmdEndRendering` already makes attachment writes visible. Write the barrier anyway, because
  Vulkan uses it.
- `Stage::eAccelerationStructure` requires `DeviceLimits::rayTracing`; using it without ray
  tracing support reports `ErrorCategory::eUnsupported`.
- `Stage::eAll` waits for and blocks every stage; it is correct, but slower than naming only
  the stages involved.
- No barrier is needed before the CPU reads results from mapped memory: [`cmdEnd`](cmdBegin.md)
  (on Vulkan) and waiting for the submission's `TimelinePoint` make GPU writes visible to the
  CPU.
- A barrier also covers earlier **submissions**: when a command list reads what a previous
  submission wrote, start it with a barrier (for example `cmdBarrier(cmd, Stage::eAll,
  Stage::eCompute)`). Do not count on submission order alone: Vulkan does not wait between
  submissions unless told to.

## Related decisions

- [P36](../design-notes/decisions.md#p36): explicit, coarse stage to stage barriers.
- [P72](../design-notes/decisions.md#p72): no resource-naming barrier.
- [P10](../design-notes/decisions.md#p10): coarse is the default.
- [P94](../design-notes/decisions.md#p94): the stages and their native mapping.
- [P68](../design-notes/decisions.md#p68): RI's own switches around its operations.
