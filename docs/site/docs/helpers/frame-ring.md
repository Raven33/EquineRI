# Frame ring

## What it does

`<RI/Helpers/FrameRing.hpp>` provides `RI::Helpers::FrameRing`. `createFrameRing(device, framesInFlight)`
creates a ring with `framesInFlight` `CommandList` objects (`2` by default) and cycles through
them so the CPU can record frame `n + 1` while the GPU executes frame `n` ([P20](../design-notes/decisions.md#p20)).

- `beginFrame` waits on `device.graphicsQueue` only if the next `CommandList` is still in flight
  on the GPU, resets it, begins recording, and returns a reference to it.
- `endFrame` ends recording, submits the `CommandList` on `device.graphicsQueue`, advances to the
  next slot, and returns the submission's `TimelinePoint`.
- `frameIndex(ring)` returns the current slot index (`0` to `framesInFlight - 1`) while recording
  a frame. Use it between `beginFrame` and `endFrame` to pick your per-frame copy of data that
  the CPU writes while the GPU may still be reading an earlier frame's copy (such as upload
  buffers or root data arrays).

Acquiring and presenting swapchain images remain your responsibility
([swapchain](../reference/swapchain.md)).

## Example

```cpp
--8<-- "snippets/ri/helpers.cpp:frame-ring"
```

## Shutdown

`destroyFrameRing` waits on `device.graphicsQueue` for every frame still in flight, destroys the
`CommandList` objects, and clears the ring. Call it **before** destroying anything the frames used
(pipelines, buffers, textures, heaps), because GPU resources may only be destroyed after the GPU
has finished using them ([P20](../design-notes/decisions.md#p20)).

```cpp
--8<-- "snippets/ri/helpers.cpp:frame-ring-shutdown"
```

Anything you replace while frames are in flight, such as a depth texture after the window is
resized, follows the same rule: wait for the `TimelinePoint` values returned by `endFrame` (or keep
the old resource alive until those points are reached) before destroying it. `ring.points` holds
each list's last point, so waiting for all of them (`for (TimelinePoint p : ring.points)
RI::wait(device.graphicsQueue, p);`) waits for every frame in flight without destroying the ring.

## Rules and errors

- `createFrameRing` stores a pointer to the `Device` you pass in. Keep that `Device` alive and at
  the same address until `destroyFrameRing` returns; do not create a `FrameRing` from a local
  `Device` that you later copy or move.
- Calling `beginFrame` twice without an intervening `endFrame`, or calling `endFrame` without an
  active `beginFrame`, is reported as a **programmer error** (`ErrorCategory::eProgrammerError`).

## How to roll your own

Keep an array of `N` `CommandList` objects alongside each list's last submitted `TimelinePoint`.
Before reusing list `i`, call `wait(queue, points[i])`, `resetCommandList(lists[i])`, and
`cmdBegin(lists[i])`. After recording, call `cmdEnd(lists[i])` and store
`points[i] = submit(queue, lists[i])`.
