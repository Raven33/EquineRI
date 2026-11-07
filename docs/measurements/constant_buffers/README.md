# P112: push-descriptor constant buffers (2026-11-05, Windows runs 2026-11-06)

`tools/constant_bench` reads the same 64-byte constant blocks three ways on one Vulkan device:

- **push**: a uniform buffer in a push-descriptor set, which is how bindful slots work (`cmdSetConstantBuffer`);
- **heap**: an index in root data into a uniform-buffer array bound once, the heap-indexed way RI already had;
- **root**: the block in the push constants themselves.

Rounds alternate the modes, and every mode's results are checked equal to push before timing (every run below: "same as push").
Each cell is the range over 3 runs of 15 rounds, as push / heap / root.

| Measure | RTX 3080 (NVIDIA 617.42) | Radeon iGPU, Windows (AMD 26.8.1) | Radeon 680M, Linux (RADV 26.2.5) |
|---|---|---|---|
| Recording one dispatch with its own block (CPU, ns) | 185–195 / 169–176 / 188–209 | 67–68 / 39–40 / 71–75 | 245–251 / 128–134 / 175–186 |
| 4096 one-group dispatches (GPU, ms) | 0.596 / 0.597 / 0.596 | 0.24–0.27 / 0.26–0.27 / 0.18–0.19 | 0.085–0.158 / 0.083–0.153 / 0.080–0.152 |
| One large dispatch reading its block 256 times per thread (GPU, ms) | 0.315 / 0.315 / 0.316 | 5.03–5.05 / 5.03–5.05 / 7.62–7.64 | 0.945–0.950 / 0.986–0.992 / 0.865–0.867 |

Builds: `clang-bench` on Linux, `clangcl-bench` on Windows (`--gpu N` picks the device; `EQUINE_GPU` does not apply to this tool).
Files: `radv_680m_run*.csv`, `rtx3080_run*.csv`, `amd_run*.csv`.
On RADV, run 3 had a higher GPU clock for the whole run; the order between the modes holds within each run.
Runs with 3 rounds put push at 2.7 ms in the large dispatch on RADV: that was warm-up, gone at 15 rounds.

Reading the numbers:
- On the GPU, a pushed constant buffer reads as fast as a heap-indexed one on all three drivers. On the AMD Windows driver, reading the block from push constants is about 50 % slower than either.
- On the CPU, a push costs more than writing a heap index: about 16–19 ns on NVIDIA, 28 ns on AMD Windows and 120 ns on RADV. At a few hundred binds per frame, that is well under 0.1 ms.

**Outcome:** push descriptors stay the Vulkan mechanism (P112).
