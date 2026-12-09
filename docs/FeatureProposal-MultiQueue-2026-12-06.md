# Compute and copy queues (P120, proposed), 2026-12-06

Status: **proposal, waiting for the user.** Decided so far: open questions 1 (B first), 2 (no fallback copy queue), 3 (one queue per kind)
4 (the point records its queue) and 5 (after the open branches merge). The rest is open. It replaces the "multi-queue
proposal drafted (P120)" that `EquineRI-Samples/FRICTION-ISSUES.md` row 69 pointed to, which
was never written down.

P37 left two things for later: compute and copy queues, and how a texture passes from one queue
to another (review C4, `docs/Review-2026-10-04.md`). This proposal covers both. Timeline points
(P20) already belong to a queue, so the queue part is mostly additive. The texture part is not,
because RI's resting layouts (L1, P95 (1)) are graphics-queue layouts.

## Why now

- The sample ports hit it: `timelinesemaphore` and `computenbody` (Sascha), `vk_timeline_semaphore`
  (nvpro) and `D3D12nBodyGravity` all use a second queue, and were adapted to one queue or skipped.
  `timelinesemaphore` also found that `submit` cannot wait on the GPU for another point
  (FRICTION.md, 2026-12-01).
- P35 keeps multiple queues among the four things RI owes a frame graph built above it.
- EquineEngineV3 E27 expects a copy queue later and changes only its internals when it arrives.

## What the hardware offers

The targets are the P3 floor (Turing, RDNA2) on D3D12 and Vulkan, and Metal (`metal-backend`).
Checked: RADV (vulkaninfo, Mesa 26.2.2, 2026-12-06); the RTX 3080 (driver 617.42) and the AMD
iGPU on Windows (Adrenalin 26.8.1, Vulkan driver 2.0.353), Vulkan and D3D12 (Agility 1.619.6),
2026-12-09, by the Windows session with a throwaway probe; the Mac mini M4 (Metal 4, macOS 27),
2026-12-09, by the Mac session with a throwaway probe under API and shader validation.

| | D3D12 (both Windows GPUs) | Vulkan, RTX 3080 | Vulkan, AMD Windows | Vulkan, RADV | Metal |
|---|---|---|---|---|---|
| Separate compute queue | yes | yes: family 2, 8 queues | yes: family 1, 4 queues | yes: family 1, 4 queues | yes: queues have no kind; render, compute and copy on all 1024 created |
| Copy-only queue | yes | yes: family 1, 2 queues | yes: family 2, 1 queue | **no**: only with `RADV_PERFTEST=transfer_queue` | not needed: every queue copies |
| Graphics queues | any number | 16 | 8 | **1** | no limit reported; 1024 created |
| GPU wait on another queue | fence, `ID3D12CommandQueue::Wait` | timeline semaphore | timeline semaphore | timeline semaphore | `MTLSharedEvent`: enough for visibility, no barrier |
| Texture usable on several queues | `COMMON` (reads, copies), simultaneous access for storage; at creation | `CONCURRENT`, families at creation | same | same | no layouts, no ownership; **residency on every queue** |
| Timestamps on the copy queue | yes on both (`CopyQueueTimestampQueriesSupported`) | yes, 64 bits | yes, 64 bits | n/a (no copy queue) | yes, at command-buffer level only |
| Copy granularity on the copy queue | none | 1×1×1 | **16×16×8** | n/a | none |

The AMD Windows copy family's granularity means texture copies on it must cover whole 16×16×8
blocks or reach the edge of the mip. RI's copy regions (P108) allow any region, so RI takes a
copy-only family only when its granularity is 1×1×1, and otherwise reports no copy queue (see
"1. Queues"). On the AMD iGPU under Vulkan there is then no copy queue (D3D12 has one).

**D3D12 results** (debug layer and GBV on, both GPUs alike; GBV was on but not shown to have
checked these accesses, so its silence is weaker evidence than the debug layer's):

- **MSAA textures cannot be simultaneous-access** (2×, 4×, 8×): `CreateCommittedResource3`
  returns `E_INVALIDARG` with "ERROR #599: … A multisampled resource cannot set
  D3D12_RESOURCE_FLAG_ALLOW_SIMULTANEOUS_ACCESS". A 1× render target with simultaneous access
  is accepted.
- **Depth resting in `COMMON`, read on the compute queue: accepted.** The direct queue switches
  `COMMON` → `DEPTH_STENCIL_WRITE`, clears, switches back and signals a fence; the compute queue
  waits and reads the right value through an SRV, with or without a `COMMON` → `COMMON` barrier
  there. No debug-layer message about it.
- **Simultaneous-access storage texture in `COMMON`**, written on the compute queue and read on
  the direct queue after a fence wait: right value, no message, with or without barriers.

**The lowest common denominator:** one graphics queue, one separate compute queue, GPU-side
waits between queues, and textures declared shared at creation. A copy queue is not common:
RADV lacks one by default, and AMD Windows has one only with a coarse granularity, so under
Vulkan on both there is no copy queue and `DeviceLimits::copyQueue` is false. Not common, so
refused: present from another queue, more than one queue of a kind (RADV has one
graphics queue). Copy-queue timestamps exist on every checked target, so they need no limit (on
Vulkan, RI also skips a copy family whose `timestampValidBits` is 0).

### Checks still to run

- **Windows:** done (above). Not done: the runtime's verdict on MSAA + simultaneous access
  without the debug layer (it is refused with it, which is enough).
- **Mac mini M4:** done (below).

**Metal results** (two `MTL4CommandQueue`s, untracked private resources, one `MTLSharedEvent`;
500 iterations each, both commit orders; a control without the wait fails every iteration):

- **The event is enough.** A buffer and a storage texture written by compute on queue A, and a
  depth texture written by a render pass on A, read correctly on queue B after
  `waitForEvent:value:`, with no barrier, flush or visibility option, and no validation message.
- **Residency must be on the second queue too.** With the residency set only on A, B read
  nothing and its stores were dropped; shader validation reported "Texture is not resident" for
  the storage texture but **nothing** for the depth texture, and with validation off the results
  were correct (A's set kept the memory resident). Validation cannot be relied on, so the Metal
  backend adds its residency sets to every queue it creates.
- **Timestamps:** only at stage boundaries (`supportsCounterSampling`); one frequency, 24 MHz. A
  command buffer with only copy work (in Metal 4, a copy in a compute encoder) takes command-buffer
  timestamps, which measure the copy (≈0.73 ms for 16 MiB). Encoder timestamps in a copy-only
  encoder do not (both give the encoder start). Encoders without a barrier overlap, so a timestamp
  between them means "after earlier work", not "before later work", which is what RI's
  `cmdWriteTimestamp` already promises (P95 (8)).
- **Queues:** no limit reported, 1024 created; the descriptor has no kind or capability, and
  every queue ran render, compute and copy work.

## What changes in the API

### 1. Queues

```cpp
enum class QueueKind : uint8 { eGraphics, eCompute, eCopy };

struct Device {
    Gpu gpu;
    DeviceLimits limits;
    Queue graphicsQueue;
    Queue computeQueue;   // invalid unless DeviceLimits::computeQueue
    Queue copyQueue;      // invalid unless DeviceLimits::copyQueue
    ...
};
```

- One queue of each kind, created with the device (user, 2026-12-09). No count to choose and no
  priorities. A count may be added later without breaking code written for one queue.
- D3D12 always has both, and Metal makes three queues of its single kind. Vulkan takes the compute queue from a compute family without graphics,
  and the copy queue from a transfer family without compute or graphics whose
  `minImageTransferGranularity` is 1×1×1 and that has timestamps. When there is none, the copy
  queue is **reported missing** (`DeviceLimits::copyQueue` false; user, 2026-12-09): no second
  compute queue stands in for it. On RADV and AMD Windows under Vulkan, copies then go on the
  graphics or compute queue, which the user chooses. The compute queue is likewise missing when
  no compute family without graphics exists.

### 2. Command lists have a kind

```cpp
CommandList createCommandList(Device &device, QueueKind kind = QueueKind::eGraphics,
                              std::string_view name = {});
```

D3D12 fixes a command list's type at creation, and Vulkan ties a command pool to a family, so the
kind must be known when the list is made. Validation builds report a command that the kind does
not allow, when it is recorded:

| Kind | Allowed |
|---|---|
| eGraphics | everything, as today |
| eCompute | everything except rendering sections, draws, resolves and graphics pipelines |
| eCopy | copies, `cmdWriteSmallData`, barriers, markers, timestamps (if the queue has them) |

Each backend also checks that a list is submitted to a queue of its own kind.

### 3. Waiting on another queue

```cpp
// A point records the kind of queue it belongs to (user, 2026-12-09).
struct TimelinePoint {
    uint64 value = 0;
    QueueKind queue = QueueKind::eGraphics;
};

TimelinePoint submit(Queue &queue, CommandList &cmd, std::span<const TimelinePoint> waits = {});
```

```cpp
TimelinePoint simulated = submit(device.computeQueue, simulate);
TimelinePoint drawn = submit(device.graphicsQueue, draw, {simulated});
```

Since the point names its queue, a wait needs no queue of its own, and validation builds report a
point given to `wait` or `isReached` on a queue of another kind (a value of the wrong queue would
otherwise wait for the wrong work, possibly forever). Value 0 is always reached, whatever its
kind, so `TimelinePoint{}` keeps its meaning; code that stores points is unchanged.

The submission starts only after each point is reached on the GPU. Vulkan waits on the other
queue's timeline semaphore at all stages. D3D12 calls `ID3D12CommandQueue::Wait` on the other
queue's fence before `ExecuteCommandLists`. Reaching a point makes every write before it visible to
the waiting queue, so no barrier is needed across queues for buffers (see 4). Waits on points of
the same queue are allowed and do nothing, since submission order already gives them.

### 4. Buffers

Buffers have no layout on D3D12. On Vulkan, RI creates every buffer `CONCURRENT` over the families
of the device's queues when there is more than one family. Ownership transfers on buffers are
therefore never needed, and buffers need no API. Usually `CONCURRENT` costs nothing on buffers
(the compression it can disable applies to images), but this is to be confirmed by measurement.

### 5. Textures: the open choice

This is the part review C4 left open. The cause:

- D3D12 textures that shaders or copies use rest in `DIRECT_QUEUE_COMMON`, which only the
  direct queue can access.
- Vulkan textures are `EXCLUSIVE`: another family needs a release barrier on the first queue and
  an acquire barrier on the second, and both name the image. Ownership is the problem even with
  `eUnified` layouts.

RI's barriers name no texture (P26, P36), so this cannot be left to the user's barriers as they
stand. There are three ways to solve it:

**A. Every texture valid on every queue** whenever the device uses a second queue. On Vulkan,
`CONCURRENT` images; on D3D12, rest in `COMMON` (shader reads and copies, but no UAV, so storage
textures need simultaneous access). Adds no API, but every texture pays, including those that
never leave the graphics queue: compression may be off for all of them.

**B. An opt-in per texture (decided first, user 2026-12-09).** A field names the queues a texture is used on:

```cpp
struct TextureDesc {
    ...
    QueueMask queues = QueueMask::eGraphics; // the queues that may use this texture
};
```

- A texture used only on the graphics queue rests exactly as today, at no cost.
- On Vulkan, a texture with more than one family is `CONCURRENT` over them, in its usual
  resting layout.
- On D3D12, a texture shared without `eStorage` rests in `COMMON` (shader reads and copies on
  every queue). With `eStorage` it gets `ALLOW_SIMULTANEOUS_ACCESS` and rests in `COMMON`. It
  stays an attachment-only texture's resting layout while attachments are allowed only on the
  graphics queue. Depth and MSAA textures cannot be simultaneous-access (checked, see above).
- The user decides one thing, at creation, and RI infers nothing (P36). It is the "opt-in
  simultaneous-access mode (C)" that L1 already listed as an alternative.
- B is also the lowest common denominator: every target can declare sharing at creation, and
  Metal needs nothing at all.
- **Shared depth and MSAA on D3D12.** Neither can be simultaneous-access (MSAA checked: error
  #599), so a depth buffer written on the graphics queue and read by async compute (Hi-Z, SSAO,
  both common), or a shared MSAA target, does not fit "simultaneous access at creation". Two
  ways: (i) refuse such a texture with more than the graphics queue in its mask; (ii) let it rest
  in `COMMON` and switch it to `DEPTH_STENCIL_WRITE` / `RENDER_TARGET` around rendering sections,
  as RI already switches attachment textures (P95 (2)); the switch names the texture inside RI
  only, so no API is added. **(ii) works** for depth on both Windows GPUs (a compute-queue read of
  depth resting in `COMMON` was accepted by the debug layer, see above), so it is the proposal.
  Its cost is one switch at the start and end of each section using the texture, to be included
  in the measurement. A shared MSAA texture with `eStorage` (writable MSAA, an optional SM 6.7
  feature) has no layout that allows UAV access on every queue: refused on D3D12.

**C. A hand-off command.** `cmdReleaseTexture(cmd, texture, toQueue)` in the last list on the
first queue and `cmdAcquireTexture(cmd, texture, fromQueue)` in the first list on the second.
On Vulkan these are the two ownership barriers; on D3D12 they are a layout change out of
`DIRECT_QUEUE_COMMON` and back. This costs no compression, but it adds the only commands that
name a texture for synchronization, and two lists must agree.

B can come first: it covers uploads on the copy queue (the common case, sampled textures, so
plain `COMMON` on D3D12) and async compute, and adds one field. C can be added later, alongside it,
if measurement shows that B's cost matters for a texture that changes queue every frame.

**Validation:** RI sees only the textures that commands name (copies, clears, attachments);
textures that shaders read through the heap are invisible to it (bindless, P35). Validation
builds report a named texture on a queue outside its mask. Shader accesses are left to the Vulkan
validation layer and GPU-AV (which report `EXCLUSIVE` misuse) and to the D3D12 debug layer and GBV.

### 5b. Metal

Metal has no queue kinds, layouts or ownership: a shared texture needs nothing, and `queues` is
only checked under validation. The one requirement found is residency: the backend adds its
residency sets to all three queues (Mac check: without it, results are silently wrong or
correct only by chance).

### 6. What stays on the graphics queue

- `present()` and the swapchain: the screen texture is graphics-only.
- RI's internal submissions (creation resets, `bindWorkGraphMemory`, etc.) wait on the CPU before
  returning, so their results are visible to every queue.
- Work graphs (D3D12 allows them on compute queues too; can be added later).

### 7. Timestamps

As P71 (3) planned, the frequency becomes per queue: `timestampFrequency(queue)`.
`DeviceLimits::timestampFrequency` stays, as the graphics queue's. Every checked target has
timestamps on its copy queue (both Windows GPUs in D3D12 and Vulkan, Metal at command-buffer level),
so there is no flag: on Vulkan RI picks only queues with timestamps; a D3D12 adapter without
`CopyQueueTimestampQueriesSupported` (none seen) would need one, to be added when it appears.
On Metal, `cmdWriteTimestamp` writes at command-buffer level in a copy list, since encoder
timestamps do not measure copies.
Pipeline-statistics queries stay on graphics and compute lists.

### 8. Native access

`RI::Vk::Native` gains each queue's `VkQueue`, family and timeline semaphore; D3D12 each
`ID3D12CommandQueue` and fence. The friction entry noted that the timeline semaphore is not
listed among native handles; it can be added now, whatever is decided here.

## Measurement (LayoutEvaluation item 6, P18)

Before B is fixed: `tools/layout_bench` gains a mode that creates every texture of a workload
shared (Vulkan `CONCURRENT` over two families, D3D12 `COMMON` / simultaneous access), and compares
it with the same workload resting as today, by the existing decision rule (P79). Run it on RADV, the
RTX 3080 and the AMD iGPU on Windows. The result gives the cost of B for one texture and of A
for all of them. Also measure buffers with `CONCURRENT` against `EXCLUSIVE` (item 4).

## Tests

- A compute list on the compute queue writing a buffer that a graphics list then draws from,
  joined by a wait on the compute point (the `timelinesemaphore` shape), on both backends.
- A copy-queue upload into a shared sampled texture, sampled on the graphics queue.
- A shared storage texture written on the compute queue and read on the graphics queue, every
  frame.
- Validation: a draw in a compute list, a list submitted to the wrong queue, a non-shared texture
  named in a copy on the copy queue, a point passed to `wait` on a queue of another kind.
- Devices without a separate queue: the limits are false and the queues are invalid.

## Open questions for the user

1. **Texture hand-off: decided (user, 2026-12-09): B first** (per-texture queue mask, set at creation); C may be added later if the measurement shows B costs too much for a texture that changes queue every frame. A is not taken.
2. **Fallback queues: decided (user, 2026-12-09): reported missing.** No usable copy-only family
   means `DeviceLimits::copyQueue` is false; no second compute queue stands in for it.
3. **Queue count: decided (user, 2026-12-09): one queue per kind for now.** A count (e.g. several
   compute queues, as `D3D12nBodyGravity` uses) may be added later; it breaks no existing code.
4. **Waits: decided (user, 2026-12-09): the point records its queue** (`TimelinePoint::queue`),
   and `submit` takes a list of points; no `QueueWait`.
5. **Order: decided (user, 2026-12-09): after `p110`, `p111` and `p112` are merged.** Multi-queue
   is then built on Vulkan and D3D12; `metal-backend` takes it when it rebases on `p110`. The
   measurement of B (LayoutEvaluation item 6) needs no new API and may run before.
6. **Shared depth and MSAA on D3D12:** (ii), rest in `COMMON` with switches around sections
   (works on both Windows GPUs), or refuse them for now (i)?
