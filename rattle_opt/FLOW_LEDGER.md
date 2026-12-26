# FLOW_LEDGER — Forceflow/libmorton

## 1. Upstream Rules & Provenance (Step 1)

- **Repository:** `Forceflow/libmorton` (fork: `offlineartisan/libmorton`)
- **Base branch:** `dev` (`upstream/dev` @ `135f11376b26669d6fe50e958196f51daf2ea367`). `upstream/main` (`1ac6131`, `v0.2.13`) has an identical tree.
- **Effective license:** MIT (`LICENSE`, Copyright (c) 2016 Jeroen Baert). No per-file copyleft headers; zero optional copyleft build flags.
- **AI policy:** None stated in `CONTRIBUTING.md`, `README.md`, or `.github/`.
- **Issue-first requirement:** None stated.
- **PR rules (`CONTRIBUTING.md`):** Target `dev` branch; zero external dependencies; describe what is solved and how it benefits the general case.
- **Open / recent PRs:** 0 open PRs; latest merged PR #93 (`dev` -> `main`, `v0.2.13`, 2026-11-11).
- **Host machine:** Linux x86-64, AMD Ryzen 9 7900X3D 12-Core Processor (AVX2, BMI2, AVX-512 BITALG), GCC 16.2.1, Clang 23.1.5, CMake 4.5.1, Zig 0.17.1, QEMU `qemu-aarch64-static`.
- **Precision Regime:** Regime A — exact unsigned integer bit-interleaving (`0 LSB` / `0`-bit drift).
- **Pre-existing LP64 defect observed on unmodified `upstream/dev`:**
  - `m3D_e_magicbits<uint32_t, uint16_t>(1, 2, 3)` returned `0` (expected `53`, matching `m3D_e_for`, `m3D_e_sLUT`, and independent bit-interleaving reference) because `sizeof(uint_fast32_t) == 8` on LP64 Linux while `morton3D_SplitBy3bits` performed `reinterpret_cast<const uint32_t*>(magicbit3D_masks32_encode)`.

## 2. Proved Rattle Kernels & FFI (`rattle-opt` branch, Steps 2–3)

- **Shared proofs reused (`@rattle_dsp_proofs//dsp_core`, 0 duplicates):**
  - `expand_bits2_u32`, `morton32_scalar`, `expand_bits2_u32x8`
  - `expand_bits2_u64`, `morton64_scalar`, `expand_bits2_u64x4`
  - `load_u32x8`, `store_u32x8`, `load_u64x4`, `store_u64x4`
  - Specs: `Rattle.dsp_core.specs.Morton::{expand2_u32, morton32_spec, expand2_u64, morton64_spec, shl32, shl64}`
  - Lemmas: `Rattle.dsp_core.specs.Lemmas.SimdLanes::{u_bin_lane, u_splat_lane}`
- **Proved crates (`#![total]`, `proved = True`, 0 axioms):**
  - `//base:libmorton_base` (`morton3d_32_encode_base`, `morton3d_64_encode_base`): proved bit-exact to `libmorton32_spec` / `libmorton64_spec` (`morton32_spec z y x` / `morton64_spec z y x`).
  - `//opt:libmorton_opt` (`morton3d_32_encode_opt` AVX2 `u32x8`, `morton3d_64_encode_opt` AVX2 `u64x4`): proved bit-exact (`0 LSB`) to `libmorton_base` over arbitrary slice lengths `n` (vector loop + scalar tail + untouched tail).
  - `//:libmorton_bridge` & `//:liblibmorton_rattle.so`: C ABI exports in `rattle_opt/include/libmorton_rattle.h`.
- **Verification checks:**
  - `bazel test --disk_cache="$RATTLE_BAZEL_DISK_CACHE" --nocache_test_results @rattle_dsp_proofs//dsp_core:dsp_core_test //base/... //opt/...`: **3/3 PASSED**.
  - `bazel build --disk_cache="$RATTLE_BAZEL_DISK_CACHE" //:libmorton_bridge //:liblibmorton_rattle.so`: **SUCCEEDED**.
  - Axiom/postulate/unproved count: **0**.
  - `dup_scan.py --min 2 --extra rattle_opt`: **0 duplicates**.
  - `objdump -d` on `liblibmorton_rattle.so`: **0 `ud2` traps** inside our 4 exported kernels; **87 AVX2 instructions** (`vpslld`/`vpsllq`/`vpand`/`vpor`/`vpxor`/`vmovdqu`).
  - **Rattle planted-bug check:** Changing `ez << u32x8::splat(2u32)` to `ez << u32x8::splat(1u32)` in `rattle_opt/opt/src/lib.rt` was rejected by AnTT (`expected type known.splat-2.result ≡ replicate 8 2, found replicate 8 1`, `//opt:libmorton_opt_test FAILED TO BUILD`). Restored and re-verified green.
  - **Direct C++ FFI parity (`rattle_opt/harness/test_rattle_ffi.cpp`):** `diffs32=0`, `diffs64=0` against both `libmorton` and independent bit-interleaving oracle across odd/boundary sizes `0..4096` + exhaustive 10-bit sweep (`digest32(4096)=0xfb16530e8ed910ab`, `digest64(4096)=0x542394fdb160a35f`).

## 3. Native C++ Backport & Triage (`perf/morton3d-constexpr-magicbits` @ `d946fc03bd4ce7e0e98ac3986664ddb704bcbd29`)

### Optimization Triage
- **Bucket A (shipped in native C++):**
  1. Cap `m3D_e_sLUT` and `m3D_e_LUT` loop iterations to `min(sizeof(coord), (sizeof(morton)*8 + 23)/24)` (eliminating 5 dead iterations / 15 dead LUT loads on LP64 where `sizeof(uint_fast16_t)==sizeof(uint_fast32_t)==8`).
  2. Replace mutable non-const static `magicbit3D_masks{32,64}_{encode,decode}` arrays and `reinterpret_cast` UB with `static constexpr uint32_t`/`uint64_t` masks and C++11 tag-dispatched `detail::morton3D_magicbits<Is64>` helpers (also fixes LP64 `m3D_e_magicbits<uint32_t, uint16_t>` returning `0`).
  3. Add zero-dependency `m3D_e_magicbits_batch` (`morton3D.h`) and `morton3D_32_encode_batch` / `morton3D_64_encode_batch` (`morton.h`) structured for automatic SSE2 / AVX2 / NEON vectorization (with fast-BMI2 dispatch for 64-bit batch and AVX2 magicbits fallback on Zen 1/2).
- **Bucket B (Rattle-only):** Formal AnTT machine-checked termination (`#![total]`), memory-safety, and 0-LSB SIMD refinement proofs on x86-64 Linux.

### Verification Matrix
- **GCC 16.2.1 CMake Release + CTest:** 4/4 passed (`libmorton-test`, `libmorton-test-bmi2`, `libmorton-test-3d-parity`, `libmorton-test-3d-parity-bmi2`); `libmorton-test-avx512` and `libmorton-test-zen2` built & passed.
- **Clang 23.1.5 CMake Release + CTest:** 4/4 passed.
- **C++ Standards (`-Wall -Wextra -Wpedantic -Werror`):** C++11, C++14, C++17, C++20 all passed on both GCC 16.2.1 and Clang 23.1.5 (8/8).
- **ASan + UBSan (`-fsanitize=address,undefined`):** Passed on GCC & Clang, both portable and `-march=haswell` (4/4).
- **ARM64 cross-compile + QEMU (`zig c++ -target aarch64-linux-musl -O3` + `qemu-aarch64-static`):**
  - `test3D_morton_parity.cpp` (`-Wall -Wextra -Wpedantic -Werror`): **PASSED** (run under emulation; correctness only, no ARM speed claims).
  - Unmodified `upstream/dev` vs patched binary output comparison: **0 diffs** over 16,384 `uint64_t` outputs.
- **Native planted-bug checks (4/4 caught RED by `test3D_morton_parity.cpp`):**
  1. 32-bit encode mask corruption (`0x030c30c3u` → `0x030c30c2u`): RED.
  2. 64-bit decode mask corruption (`0x10c30c30c30c30c3ull` → `0x10c30c30c30c30c2ull`): RED.
  3. `m3D_e_sLUT` loop bound off-by-one (`max_bytes - 1`): RED.
  4. `m3D_e_magicbits_batch` 32-bit z shift corruption (`<< 2` → `<< 1`): RED.
- **Two-reference check:**
  - Compatibility (vs `upstream/dev` `m3D_e_sLUT`, `m3D_e_LUT`, `m3D_e_for`, `m3D_e_BMI`, `uint_fast*` magicbits): **0 differences** over all tested inputs on x86-64 and ARM64 QEMU.
  - Accuracy (vs independent bit-by-bit interleaver): **0 differences** (`0 LSB`) across exhaustive 10-bit 32-bit and comprehensive 21-bit 64-bit inputs (including fixed-width `uint32_t`/`uint16_t` where unmodified upstream returned `0` for `m3D_e_magicbits`).

### Complete Cost (`g++ 16.2.1 -O3 -std=c++17`, x86-64 Linux)
- **Linked binary size (`size` on minimal program calling `morton3D_{32,64}_encode`, `m3D_{e,d}_magicbits`):**
  - Upstream: `text=9306 B`, `data=632 B`, `bss=8 B`, `dec=9946 B`
  - Patched: `text=8818 B`, `data=632 B`, `bss=8 B`, `dec=9458 B` (**-488 B `.text`**)
- **Runtime helpers (`nm -u` diff):** **0 new undefined symbols**.
- **Stack frames (`g++ -O3 -fstack-usage`):**
  - Scalar wrappers: `e32=16 B` (0 delta), `e64=16 B` (0 delta), `m64=8 B` (0 delta), `d64=24 B` (0 delta), `main=80 B → 64 B` (-16 B).
  - Batch helpers: `m3D_e_magicbits_batch(u32)=8–16 B`, `m3D_e_magicbits_batch(u64)=56 B`, `morton3D_64_encode_batch=56 B`.
- **Maintenance cost:** +162/-26 LoC in `include/libmorton/{morton.h,morton3D.h}`, +270 LoC new parity test + 35 lines in `test/CMakeLists.txt`; zero new dependencies or build options.

## 4. Pinned CPU-0 Benchmarks (`taskset -c 0`, AMD Ryzen 9 7900X3D, median of 25 rounds × 200)

### N = 4096 (headline workload, µs per 4096-element batch)

| Compiler & Flags | Workload | `upstream-shipped` | `native-backport` | Speedup | `rattle-base` FFI | `rattle-opt` FFI |
|---|---|---:|---:|---:|---:|---:|
| `g++ 16.2.1 -O3` (default) | `morton3D_32_encode` loop (existing API, `sLUT`) | `19.488 µs` | **`7.487 µs`** | **2.60×** | `1.642 µs` | `1.632 µs` |
| `g++ 16.2.1 -O3` (default) | `morton3D_64_encode` loop (existing API, `sLUT`) | `19.506 µs` | **`7.684 µs`** | **2.54×** | `4.971 µs` | `3.856 µs` |
| `g++ 16.2.1 -O3` (default) | `morton3D_32_encode_batch` vs upstream loop | `19.309 µs` | **`2.725 µs`** | **7.09×** | `1.642 µs` | `1.632 µs` |
| `g++ 16.2.1 -O3` (default) | `morton3D_64_encode_batch` vs upstream loop | `31.799 µs` | **`7.750 µs`** | **4.10×** | `4.971 µs` | `3.856 µs` |
| `clang++ 23.1.5 -O3` (default) | `morton3D_32_encode` loop (existing API, `sLUT`) | `12.886 µs` | `12.833 µs` | 1.00× | `1.642 µs` | `1.632 µs` |
| `clang++ 23.1.5 -O3` (default) | `morton3D_64_encode` loop (existing API, `sLUT`) | `12.641 µs` | `13.162 µs` | 0.96× | `4.971 µs` | `3.856 µs` |
| `clang++ 23.1.5 -O3` (default) | `morton3D_32_encode_batch` vs upstream loop | `8.372 µs` | **`4.504 µs`** | **1.86×** | `1.642 µs` | `1.632 µs` |
| `clang++ 23.1.5 -O3` (default) | `morton3D_64_encode_batch` vs upstream loop | `11.586 µs` | `11.261 µs` | 1.03× | `4.971 µs` | `3.856 µs` |
| `g++ 16.2.1 -O3 -march=haswell` | `morton3D_32_encode_batch` vs upstream BMI2 loop | `3.992 µs` | **`1.438 µs`** | **2.78×** | `1.642 µs` | `1.632 µs` |
| `g++ 16.2.1 -O3 -march=haswell` | `m3D_e_sLUT` 32-bit / 64-bit (explicit) | `35.834 / 32.921 µs` | **`15.482 / 11.155 µs`** | **2.31× / 2.95×** | — | — |
| `clang++ 23.1.5 -O3 -march=haswell` | `morton3D_32_encode_batch` vs upstream BMI2 loop | `2.879 µs` | **`1.659 µs`** | **1.74×** | `1.642 µs` | `1.632 µs` |
| `g++ 16.2.1 -O3 -march=znver2` | `morton3D_32_encode_batch` vs upstream BMI2 loop | `3.496 µs` | **`1.539 µs`** | **2.27×** | `1.642 µs` | `1.632 µs` |
| `clang++ 23.1.5 -O3 -march=znver2` | `morton3D_32_encode_batch` vs upstream BMI2 loop | `3.208 µs` | **`1.317 µs`** | **2.44×** | `1.642 µs` | `1.632 µs` |

### Scaling across N = 64 (L1-hot) and N = 65536 (large)
- `g++ -O3` default `morton3D_32_encode`: `0.302 → 0.118 µs` (2.56×, N=64), `309.96 → 122.52 µs` (2.53×, N=65536).
- `g++ -O3` `morton3D_32_encode_batch`: `0.318 → 0.044 µs` (7.23×, N=64), `149.37 → 43.95 µs` (3.40×, N=65536).
- `g++ -O3 -march=haswell` `morton3D_32_encode_batch`: `0.044 → 0.023 µs` (1.91×, N=64), `58.63 → 22.95 µs` (2.55×, N=65536).
- `clang++ -O3` `morton3D_32_encode_batch`: `0.140 → 0.070 µs` (2.00×, N=64), `138.62 → 69.88 µs` (1.98×, N=65536).
- `rattle-opt` vs `native-backport` note: Under `-march=haswell`, native C++ `morton3D_32_encode_batch` (`1.438 µs`) matches and slightly beats `rattle-opt` FFI (`1.632 µs`, 113% capture) because GCC unrolls the 8-wide AVX2 loop with zero FFI call overhead. Under plain `-O3` (SSE2 only), `rattle-opt` (`1.632 µs` / `3.856 µs`) stays ahead of SSE2 native (`2.725 µs` / `7.750 µs`) because Rattle compiles with AVX2 enabled.
