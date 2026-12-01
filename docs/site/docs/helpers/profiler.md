# GPU profiler

## What it does

`<RI/Helpers/Profiler.hpp>` measures named, nested scopes on the GPU ([P51](../design-notes/decisions.md#p51)).
`beginScope` and `endScope` each write a timestamp and open or close a marker region, so
the scopes appear in RenderDoc, PIX, and Nsight ([debugging](../reference/debugging.md)).
`createProfiler` allocates a query pool and readback buffer for up to `maxScopes` scopes
per frame (256 by default).

Each frame, call `resolveProfiler` before `cmdEnd` to copy the written timestamps into
readback memory; all opened scopes must be closed first. Once the GPU reaches the frame's
[`TimelinePoint`](../concepts/timeline.md), call `profilerResults` to read each `ScopeTime` (`name`, `depth`, and
`milliseconds`) in `beginScope` order and reset the profiler for the next frame.
Calling `beginScope` beyond `maxScopes`, `endScope` with no scope open, or
`resolveProfiler` with a scope still open reports a programmer error.

One `Profiler` serves one frame at a time because it holds a single query pool and
readback buffer. When several frames are in flight, keep one `Profiler` per frame and
index them with `frameIndex(ring)` ([frame ring](frame-ring.md)).

The profiler keeps a pointer to the `Device` you created it with: keep the device at the
same address, and alive, until you call `destroyProfiler`.

## Example

```cpp
--8<-- "snippets/ri/helpers.cpp:frame-ring"
```

## How to roll your own

Create a timestamp `QueryPool` with `2 * maxScopes` queries and a `MemoryKind::eReadback`
buffer sized for `uint64` timestamps. Record `cmdWriteTimestamp` at the start and end of
each scope, along with `cmdBeginMarker` and `cmdEndMarker` if you want the scopes in GPU
debuggers, and call `cmdResolveQueries` before `cmdEnd` to copy the timestamps into the
readback buffer. Once the frame's `TimelinePoint` is reached, read the `uint64` ticks
from the mapped buffer, convert differences to milliseconds using
`device.limits.timestampFrequency` (ticks per second), and call `resetQueries` on the
pool before reusing it on the next frame.
