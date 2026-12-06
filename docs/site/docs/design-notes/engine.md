---
title: EquineEngineV3
---

# EquineEngineV3

EquineEngineV3 is the convenience layer built on RI: it makes the decisions RI leaves to its
users (memory, descriptor slots, frames in flight, constant memory, shaders from source with
hot reload, the display), so that researchers can spend their time in shaders. It is a
library with optional modules (agent channel, snapshots, benchmarker, ImGui), designed and
built in its own private repository, `Raven33/EquineEngineV3`. This page describes how the
two repositories depend on each other and how a change in one reaches the other.

The engine keeps its own records, in the same form as RI's:

- `CONTEXT.md`: its decisions, numbered `E1`, `E2`, …, and its open questions (`O1`, …);
- `docs/GrillLog.md`: the design interview, round by round, with the user's answers.

On this page, `P` numbers are RI's decisions and `E` and `O` numbers are the engine's.

## The rule between the two

RI is designed for itself ([P80](decisions.md#p80)): the engine must not shape or leak into
RI's API, and RI makes no provision for it. The rule holds the other way too: RI's decisions
do not bind the engine, which may track state, keep handles and make opinionated choices
that RI refuses (E1 to E3).

The engine still finds things RI lacks. When it does, the change is decided in RI, by the
user, as an RI decision with its own reason, and recorded in RI's `CONTEXT.md` like any
other. Two decisions came about this way:

- **Copy regions** ([P108](decisions.md#p108)): `copyLayout`, `cmdCopyBufferToTexture`,
  `cmdCopyTextureToBuffer` and `cmdCopyTexture` take a `Rect` region, so the engine can read
  back part of a texture (E27).
- **No window helper** ([P109](decisions.md#p109)): RI ships no GLFW code; GLFW is only a
  dependency of RI's own tests and doc snippets. The engine owns its windows and its own
  GLFW submodule (E13, E28).

The same discussion settled which helpers stay in RI. The rule (O14): a helper stays in RI
if a user of RI without the engine needs it and it holds no opinion. Under that rule every
helper stayed, the shader compiler and the profiler included; the engine wraps them (E28).
An earlier engine decision (E9) had moved those two into the engine; E28 replaced it.

## What the engine provides that RI leaves out

RI leaves frame structure, lifetime policy, synchronization strategy and anything
opinionated to its users ([P15](decisions.md#p15)). The engine is where those decisions are
made. In each item below, the first sentence is what the engine does and the second is what
RI offers in its place.

**Resources and memory**

- **Handles.** Every buffer, texture and pipeline is an engine handle that keeps its
  identity when the object behind it is recreated, for example on a resize or a hot reload
  (E14). RI objects are plain structs whose lifetime you manage.
- **Memory placement and descriptor slots.** The engine's context sets up the device, a
  descriptor heap that assigns slots automatically, the memory allocator and the frame ring
  (E16). In RI you place every resource and choose every heap slot.
- **Deferred destruction.** The engine frees an object only after the GPU has finished
  with it, using timeline points. RI destroys immediately ([P20](decisions.md#p20)).

**Recording and submission**

- **A recording model.** You call `begin(ctx)`, then the recording calls on the context,
  then `submit(ctx)`, which returns the timeline point (E25). RI gives command lists and
  `submit`.
- **Frames in flight.** The engine hides the number of frames in flight and recycles each
  submission's memory. RI has no frame concept, which is why it is an interface and not an
  engine ([P13](decisions.md#p13)).
- **Uploads and readbacks.** They are copies recorded in a submission and ready at its
  timeline point; a readback is a handle whose bytes you `take` or `copy` (E27). RI gives copy
  commands, copy layouts and mapped memory.

The engine does not take over barriers: you still write
`Equine::barrier(ctx, before, after)` (E15). Under RI's layout and barrier model a tracker
would add nothing (see the table [below](#what-the-engine-relies-on)).

**Shaders and constants**

- **Shaders from source.** The engine compiles shaders at run time and reloads them when the
  file changes; on a compile error it keeps the previous pipeline and reports DXC's error
  (E18, E19). RI consumes bytecode only ([P29](decisions.md#p29)).
- **Constants as C++ structs.** The `EQ_TRACK` macro lists the fields to upload, in the
  shader's order. The engine packs them by the D3D constant-buffer rules, copies them into
  the submission's memory when `uniforms()` is called, and checks its packing against DXC
  when the project is configured (E17, E22 to E24). RI checks only the root data size.

**Display**

- **A ready-made target.** Your code draws into `display.target`, which follows the window
  size or is pinned to a fixed size. The engine copies it into the swapchain, draws the
  overlay and presents; a headless run gets the same target without a window (E13). RI gives
  swapchains, `acquire` and `present`, and creates no window
  ([P43](decisions.md#p43), [P109](decisions.md#p109)).
- **Windows and input.** The engine includes GLFW (E28).

**Measurement**

- **Timing.** Per-pipeline GPU timing and counters can be switched on and off at run time,
  alongside named scopes, and results are averaged over a sliding window without waiting
  on the GPU (E26). It is built on RI's `Profiler` and `Statistics` helpers, which only
  measure.

**Optional modules**, none of which RI has an equivalent for:

- **Agent channel:** a local TCP connection and the `eqctl` command-line client, to read
  and set values, take screenshots and read data back from a running app (E18, E20).
- **Snapshots:** retake a paper's figure with identical pixels, from the exposed values and
  a version stamp (E29).
- **Benchmarker:** sweeps parameters, runs each combination until the measurement is
  statistically stable, and writes CSV (E30).
- **ImGui:** drawn by the engine's own renderer through RI (E31).
- **Exposed values:** a list of named values in the engine's core, which these modules read
  (E20).

In short, RI gives control and a few replaceable helpers. The engine decides memory,
lifetimes, frames, constants, shader iteration, display and measurement for you, and you can
still reach RI or the native API whenever you need to (E2).

## How the engine builds against RI

```mermaid
flowchart TB
    apps["Engine apps (particles, grass)"] --> modules["Optional modules: agent, snapshots, bench, ImGui"]
    apps --> core
    modules --> core["EquineEngine core: context, handles, display"]
    core --> helpers["RI helpers (EquineHelpers&lt;backend&gt;)"]
    core --> ri["RI (Equine&lt;backend&gt;Backend)"]
    helpers --> ri
    ri --> native["Vulkan or D3D12"]
```

- RI is a git submodule of the engine, at `external/EquineRI`, added with
  `add_subdirectory` as described in [Use RI in your project](../getting-started/use-in-your-project.md).
  The submodule pins one RI commit, so an RI change reaches the engine only when the engine
  moves its submodule forward. To see which RI commit the engine uses, run
  `git submodule status` in the engine's repository.
- Like RI ([P83](decisions.md#p83)), the engine builds one library per backend,
  `EquineEngineVulkan` and `EquineEngineD3D12`, from the same sources. Each links RI's
  backend library and helper library for that backend publicly, so engine apps can call RI
  directly.
- Engine shaders include RI's `shaders/equine/root.hlsli` for `EQ_ROOT_DATA`
  ([P45](decisions.md#p45)), and the engine compiles shaders at run time with RI's
  `ShaderCompiler` helper, which applies RI's compile rule
  ([P93](decisions.md#p93), [P94](decisions.md#p94)).

## What the engine relies on

Users of the engine can always reach RI and the native API, and doing so must not stop them
from using the engine's other facilities (E2). Every engine buffer, texture and pipeline is
an engine handle, and `Equine::ri(ctx, handle)` returns the RI object behind it (E14). E14
also plans `adopt(object)`, which would put an object created through RI under the engine's
management; it is not implemented yet. Within a recording,
`Equine::cmd(ctx)` is the open RI command list (E25). So most of RI's public API is reachable
from engine code, and a change to it can break engine apps, not only the engine.

Beyond that, the engine is built on these RI behaviours. Changing one of them changes the
engine's design, not only its code:

| RI behaviour | What the engine builds on it |
|---|---|
| RI handles image layouts, and barriers name no resource ([P16](decisions.md#p16), [P72](decisions.md#p72)). | No automatic barriers: users write `Equine::barrier(ctx, before, after)`, a thin wrapper of `cmdBarrier` (E15, E25). The engine keeps no per-resource access tracking. |
| Shaders are compiled with `-fvk-use-dx-layout`, so constant buffers follow the D3D constant-buffer packing on both backends ([P54](decisions.md#p54), [P93](decisions.md#p93)). Root data does not: DXC packs Vulkan push constants tightly, and RI's Vulkan backend refuses a root data block whose offsets differ from D3D12's. | Constant and root data structs are packed from their C++ field types alone, with no reflection (E22 to E24). The engine's configure step compiles probe shaders with the build's DXC and stops if its offsets differ from the engine's packing rules. |
| Root data size comes from the shader and is checked against the C++ struct ([P24](decisions.md#p24), [P45](decisions.md#p45)). | The engine's `EQ_TRACK` structs are uploaded whole; RI checks their size (E17). |
| Timeline points, `wait` and `isReached` ([P20](decisions.md#p20)). | Every recording ends in `submit(ctx)`, which returns a timeline point; uploads and readbacks become ready at that point (E25, E27). |
| The helpers `FrameRing`, `MemoryAllocator`, `SlotAllocator`, `Profiler`, `Statistics`, `Grid` and `ShaderCompiler` ([P41](decisions.md#p41)). | The engine's context wires them with defaults (E16), and its timing is built on `Profiler` and `Statistics` (E26). It does not use `Transfers` or `TypedCommands`; uploads and readbacks are its own (E27). |
| Copy regions ([P108](decisions.md#p108)). | Texture uploads and readbacks of one mip and a region (E27). |
| `RI::Window`, swapchains, `acquire` and `present` ([P43](decisions.md#p43)). | The display copies its target into the acquired swapchain texture, draws the overlay (ImGui) and presents (E13, E31). |

## What the engine asks of RI

These are requirements or wishes the engine has recorded. None is an RI decision yet,
except where noted.

- **MSVC.** The engine must compile with MSVC as well as clang, clang-cl and GCC (E8), so
  RI's public headers must compile with MSVC too. RI's own toolchain names only clang-cl and
  clang ([P14](decisions.md#p14)). The engine's first verification (2026-10-20, MSVC 19.44,
  `/W4`) built RI and recorded `/W4` warnings in RI's D3D12 and Vulkan backends; they are
  listed under "Verification" in the engine's `CONTEXT.md` and were not fixed in RI.
- **Upload and readback rings.** The engine keeps per-submission constant memory itself
  until RI's proposed rings helper (H1, `docs/FeatureProposal-Rings-2026-10-16.md` in this
  repository) exists (E18).
- **Bindful constant buffers** (O15, long term): `ConstantBuffer<T>` declared at a register
  beside the bindless heap, to get DXIL reflection of constant layouts and to ease porting
  older shaders. It would need an RI proposal, since RI is bindless only today
  ([P6](decisions.md#p6)).

## Changing RI with the engine in mind

P80 still applies: the engine's needs are a reason to raise a question in RI, not to decide
it. In practice:

- The engine pins an RI commit, so nothing in the engine breaks when RI changes. The cost
  shows up when the engine next moves its submodule forward. A change to a signature or to
  one of the behaviours in the table above is worth a line in the commit message, so the
  person who moves the submodule knows what to look for.
- To try an RI change in the engine before it is merged, move the engine's
  `external/EquineRI` to your RI commit (for example `git fetch <path to EquineRI> <branch>`
  then `git checkout FETCH_HEAD` inside that folder) and build an engine preset, such as
  `debug-vulkan`.
- The sample ports in `EquineRI-Samples` use RI directly, not through the engine, and are
  maintained separately.
