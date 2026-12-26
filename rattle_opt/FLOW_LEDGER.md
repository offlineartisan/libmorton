# FLOW_LEDGER — Forceflow/libmorton

## 1. Upstream Rules & Provenance (Step 1)

- **Repository:** `Forceflow/libmorton` (fork: `offlineartisan/libmorton`)
- **Base branch:** `dev` (`upstream/dev` @ `135f11376b26669d6fe50e958196f51daf2ea367`)
- **Effective license:** MIT (repo root `LICENSE`, no per-file copyleft headers, zero optional copyleft dependencies). `rattle-opt` is permissible to publish if requested, kept local unless explicitly authorized.
- **AI policy:** None stated in `CONTRIBUTING.md`, `README.md`, or `.github/`.
- **Issue-first requirement:** None stated.
- **PR rules (`CONTRIBUTING.md`):** Target `dev` branch; zero external dependencies; describe what is solved and why it benefits the general case.
- **Open / recent PRs:** 0 open PRs; latest merged PR #93 (`dev` -> `main`, `v0.2.13`, 2026-11-11).
- **Host machine:** Linux x86-64, AMD Ryzen 9 7900X3D 12-Core Processor (AVX2, BMI2, AVX-512 BITALG), GCC 16.2.1, Clang 23.1.5, CMake 4.5.1, Zig 0.17.1, QEMU `qemu-aarch64-static`.
- **Precision Regime:** Regime A — exact unsigned integer bit-interleaving (`0 LSB` / `0`-bit drift).
- **Pre-existing LP64 defect observed on unmodified `upstream/dev`:**
  - `m3D_e_magicbits<uint32_t, uint16_t>(1, 2, 3)` returned `0` (expected `53`, matching `m3D_e_for`, `m3D_e_sLUT`, and independent bit-interleaving reference) because `sizeof(uint_fast32_t) == 8` on LP64 while `morton3D_SplitBy3bits` performed `reinterpret_cast<const uint32_t*>(magicbit3D_masks32_encode)`.

## 2. Jev Proof Match & `dsp_core` Reuse (Step 2)

- `jev_proof_match.py` run on `include/libmorton/morton3D.h` errored on unrelated `load_f64x4` lookup; inspected `/home/offlineartisan/rattle/proofs/dsp_core/` directly per `rattlecage` Step 2.
- Directly reused `@rattle_dsp_proofs//dsp_core` primitives (0 duplicates):
  - `expand_bits2_u32`, `morton32_scalar`, `expand_bits2_u32x8`
  - `expand_bits2_u64`, `morton64_scalar`, `expand_bits2_u64x4`
  - `load_u32x8`, `store_u32x8`, `load_u64x4`, `store_u64x4`
  - Specs: `Rattle.dsp_core.specs.Morton::{expand2_u32, morton32_spec, expand2_u64, morton64_spec, shl32, shl64}`
  - Lemmas: `Rattle.dsp_core.specs.Lemmas.SimdLanes::{u_bin_lane, u_splat_lane}`

*(Rattle proofs, planted-bug checks, native backport verification, cost audit, and pinned benchmarks populated in Steps 2–5 below.)*
