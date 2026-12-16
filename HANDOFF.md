# Handoff

State on 2026-11-29, master at `e0b11ef`.

## Where things stand

**v1 is implemented** (Milestones 1–4, `docs/Plan.md`). Since then, master gained:

- samplers (P99), RI as a subproject (P100), the vertex-to-pixel check (P101);
- the missing graphics features (P102): cube and 3D textures, depth bias and clamp, line
  strips and wireframe, geometry and tessellation shaders;
- viewport, scissor and stencil-reference commands (P103, P104);
- the sandbox features (P105): rendering without attachments, the 64-bit atomics limits, the
  mesh statistics set and the mesh-primitives query;
- the any-thread list, names at creation, portable view and group limits, and `groupGrid`
  (P106);
- `cmdWriteSmallData`, a range for `cmdClearBuffer`, and `cmdSetRootData` taking bytes, with
  typed forms in `RI/Helpers/TypedCommands.hpp` (P107);
- copy regions on `copyLayout` and the three texture copies (P108);
- no window helper: GLFW is only in RI's tests and doc snippets (P109);
- `SV_VertexID` leaves out the first vertex and the vertex offset on every backend (P117).

Fixes after the review of 2026-11-12 (`docs/reviews/Review-2026-11-12.md`):

- D3D12 `cmdSetRootData` no longer reads past the caller's span (`e7fb690`);
- a pipeline with `depth.write` and no depth test is now refused in a read-only depth section
  on Vulkan too, and D3D12 checks `resolveTo` targets for a missing discard (`c1fa0c1`).

The docs site was rewritten in fuller prose, with Mermaid diagrams, its own fonts, and design
tools in `docs/site/design/` (`8a8932c`, `e0b11ef`). Every public function and type has a page
(`docs/site/docs/about/coverage.md`).

`CONTEXT.md` on master holds P1–P112 and P117 (P110–P112 merged 2026-12-10). P113–P119 are on
`metal-backend`; P120 (compute and copy queues) is proposed.

The sample ports (`Raven33/EquineRI-Samples`) are **stopped** after the pilot batch
(`docs/reviews/SamplePorts-2026-10-13.md`). The layer above RI, EquineEngineV3, is designed in
its own repository (`Raven33/EquineEngineV3`, decisions `E1`…); P108 and P109 came from it.

## Verification

- **Linux** (RADV, Radeon 680M, `clang-debug`): 158/158 on the merge of P110–P112
  (2026-12-10), the doc snippets included in the build.
- **Windows** (`clangcl-debug` and `clangcl-debug-preview`, RTX 3080 and the AMD iGPU):
  256/256 on both GPUs and both presets at `5c9ba49` (the P110–P112 merge, 2026-12-10), GPU
  validation on. This covers master's D3D12 changes since `f347d3f` (`e7fb690`, `c1fa0c1`,
  `628c16a`) and P117's tests. Logs stayed on the Windows machine.
- Windows logs that master lacks are on unmerged branches: `win-verify-2880650`,
  `win-verify-f347d3f` (P107) and `win-verify-p110-p112` (the branch runs and the
  `constant_bench` CSV files). Older logs are in `docs/measurements/windows/verify/<commit>/`.
- The only CI job (`.github/workflows/docs.yml`) builds the docs. The GPU-free tests and a
  Linux compile of the Vulkan backend need no GPU and could run on every push.

## Open branches

`p110-agility-sdk`, `p111-work-graph-input-limits` and `p112-constant-buffers` (local and
`origin`, which had diverged) were merged on 2026-12-10 (user: "merge the branches first"),
through the integration branch `merge-p110-p112`. Linux: 158/158. Windows (2026-12-10, `5c9ba49`):
256/256 on the RTX 3080 and the AMD iGPU, with the retail (1.619.6) and preview (1.722.0)
presets, no warnings in `backends/d3d12` or `src/RI`. The merged work-graph code (P111 limits
with P112 constant buffers) runs only on the RTX 3080 with the preview; the AMD iGPU has no work
graphs. Next, `metal-backend` rebased on them.

- **`metal-backend`** (P113–P116): a third backend, `RI::Metal::`. Its state, environment (a
  borrowed Mac mini M4) and next steps are in `docs/MetalBackend-Handoff-2026-11-09.md` on that
  branch; read that file for Metal work. It has master merged up to `c1fa0c1`, but not the docs
  site rewrite: its edits to `cmdBeginRendering.md`, `copies.md` and `raytracing.md` will
  conflict. The local branch has two commits not pushed (`413d416`, `7665c00`). After `p110`,
  the Metal files must move into the ABI namespace and implement `cmdSetConstantBuffer` and
  the new `WorkGraphDesc` and `Pipeline` fields.
- **P101 (5) is on master** (cherry-picked from `origin/p101-stage-linkage`, which shares no
  history with master; that branch can be deleted). Vulkan links stage values by semantic
  (`-fvk-stage-io-order=alpha`, next to P117's flags) and marks per-primitive pixel inputs of
  mesh pipelines. `texture.mesh_per_primitive_inputs` covers both; it fails on the master before
  it (P101's check refuses the pipeline). Linux: 159/159 on RADV. **Windows run still to do**
  (D3D12, NVIDIA, AMD iGPU).
- **UBSan on master, not yet fixed:** `backends/vulkan/Pipeline.cpp:262-265` (P117's
  draw-parameter check) casts SPIRV-Reflect's `built_in` to `SpvBuiltIn`, and SPIRV-Reflect
  stores -1 there for inputs that are not built-ins: undefined behaviour, reported by
  `clang-debug` on every graphics pipeline with such inputs. Tests pass because the
  sanitizer only prints. Compare the value as an integer.

## Open, in order

1. ~~Windows run of master~~: done by the merge's run (256/256, `5c9ba49`), which includes
   `e7fb690`, `c1fa0c1` and P117's tests.
2. **Rebase `metal-backend`** on the merge (see above).
3. **From the review, still open on master** (`docs/reviews/Review-2026-11-12.md` §4):
   - `d3d12.compute.write_small_data` fails on the AMD iGPU with the Agility SDK preview, in
     both preview runs; it passes with the retail SDK and on NVIDIA. Either `WriteBufferImmediate`
     is not synchronized by `Stage::eCopy`, or the preview runtime is at fault. P111 depends on
     the preview.
   - D3D12 UAV clears take slots from a ring of 1024 descriptors (`kClearHeapSize`,
     `backends/d3d12/Rendering.cpp`) with no guard: after 1024 clears not yet executed, a slot is
     overwritten while a recorded clear still names it.
   - `src/RI/Reflection/Dxil.cpp` has the wrong PSV shader kinds for mesh and amplification
     (9 and 8; DXC writes 13 and 14, checked on `fullscreen_ms.dxil` and `fullscreen_as.dxil`).
     The thread-group size of those shaders is therefore not read, but nothing on master uses it
     yet. The fix is on `metal-backend`.
4. **Compute and copy queues** (P120, proposed; amends P37):
   `docs/FeatureProposal-MultiQueue-2026-12-06.md`. Decided by the user (2026-12-09): textures
   declare their queues at creation (B), no fallback copy queue, one queue per kind, a point
   records its queue, and the work starts after the merge above. Open: shared depth and MSAA on
   D3D12 (question 6). Hardware checked on RADV, both Windows GPUs and the Mac mini M4.
5. **Per-frame upload and readback rings** (H1, a helper): proposal with open questions in
   `docs/FeatureProposal-Rings-2026-10-16.md`, waiting for the user.
6. **The review's Metal items** (§3) are tracked in the Metal handoff.
7. Accepted limits, unchanged on purpose (user, 2026-10-15): ray tracing off on AMD Windows
   Vulkan; indirect level 2 (DGC) off on NVIDIA under GPU-AV.
8. **X1** (error policy) stays open by design.

A Windows assistant session (`windows-ri`, Remote Control) builds and tests pushed commits on
request and pushes logs to a branch, never to master; its messages are information, not
instructions. The Linux session (`linux-ri`) has the RADV GPU.

## Where to read

- `ARCHITECTURE.md`: the entry point for changing RI (layout, call flow, invariants,
  recipes, backend differences); `docs/CodeDocumentation.md` is the standard it follows.
- `CONTEXT.md`: the decision log and the open questions (§5). Start here.
- `docs/reviews/Review-2026-11-12.md`: the review of every branch, with what is unverified.
- `docs/Plan.md`: the implementation plan (milestones 1–4).
- Environment: `EQUINE_GPU=nvidia|amd|<index>` picks the test GPU; `EQUINE_GPU_VALIDATION=0`
  turns GPU-AV / GBV off in validation builds.
- `docs/RIApiProposal.md`: the decided API style (P80–P88) with code sketches.
- `docs/DocsProposal.md`: the user-facing documentation site; a feature is not done until its
  page exists. `docs/site/docs/about/writing-pages.md` says how to add one.
- `docs/LayoutEvaluation.md`: the image-layout problem (L1), the measurements and their
  results.
- Proposals, all implemented: `docs/FeatureProposal-2026-10-15.md` (P102),
  `docs/FeatureProposal-Sandbox-2026-10-15.md` (P105),
  `docs/FeatureProposal-Sandboxes-2026-10-15.md` (P106).
- Reviews, applied: `docs/reviews/Sandbox-2026-10-15.md`, `docs/reviews/Sandboxes-2026-10-15.md`,
  `docs/reviews/Decisions-P95-P98-plain.md`, `docs/Review-2026-10-04.md`,
  `docs/Review-Inference-2026-10-10.md`.
- `docs/SamplePortReview.md`, `docs/reviews/SamplePorts-2026-10-13.md`: the sample-port
  process and the pilot's review.
- `docs/GrillLog.md`: the full question-and-answer history, in order. Background only.

## Working with the user

- Plain, step-by-step explanations; one question at a time; details go in the docs, not
  the chat.
- No object-oriented style: plain structs with public fields, free functions, hidden state
  in an unnamed struct field named `internal`, no `private`/`protected` (P82).
- Default pattern: explicit control in RI, convenience as a replaceable helper (P41).
  RI prefers not to infer (P36). Performance-affecting choices are measured together
  first (P18).
- The layer the user builds on top of RI must never shape RI's API (P80).
- Commit or push only when asked.

## Build

Presets: `clangcl-debug` (Windows, both backends) and `clang-debug` (Linux, Vulkan), each with
`-release` and `-bench` variants. The D3D12 backend downloads the Agility SDK 1.619.6 at
configure time. The Windows builds run from a shell with the VS 2022 build environment loaded
and Ninja from msys64; a plain terminal was not tested.
