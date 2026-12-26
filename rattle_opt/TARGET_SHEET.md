# Target Sheet: Forceflow/libmorton

## 1. Repository & Upstream Policy

- **Upstream URL:** `https://github.com/Forceflow/libmorton`
- **Fork URL:** `https://github.com/offlineartisan/libmorton`
- **Base branch:** `dev` (`upstream/dev` @ `135f11376b26669d6fe50e958196f51daf2ea367`). `CONTRIBUTING.md` explicitly requires: *"Create a PR to the `dev` branch"* and *"Don't pull in any external dependencies"*. (`upstream/main` @ `1ac6131`, tag `v0.2.13`, has an identical tree to `upstream/dev`.)
- **License:** MIT (`LICENSE`, Copyright (c) 2016 Jeroen Baert). All target headers (`include/libmorton/morton.h`, `morton3D.h`, `morton3D_LUTs.h`, `morton_BMI.h`, `morton_common.h`) carry no separate copyleft headers; repo is clean permissive MIT with zero optional copyleft build flags.
- **AI policy:** None stated in `CONTRIBUTING.md`, `README.md`, or `.github/`.
- **Issue-first policy:** None stated.
- **Formatter / style:** Tab-indented C++11 header-only code inside `namespace libmorton`, no `.clang-format` file in repo. Match surrounding tab indentation, naming (`m3D_e_*`, `m3D_d_*`, `morton3D_*`), and C++11 compatibility (no C++17 `if constexpr` required).
- **Warning gates:** `test/CMakeLists.txt` compiles with `-Wall -Wextra -Wpedantic` (GCC/Clang) and `/W3` (MSVC).
- **Dependencies:** Zero external dependencies — standard C++ headers only (`<stdint.h>`, `<stddef.h>`, `<algorithm>`, `<math.h>`, optional `<immintrin.h>` gated on SIMD macros).
- **Work in flight:** Zero open PRs on `Forceflow/libmorton` as of check (`gh pr list --repo Forceflow/libmorton --state open` is empty). Most recent merged PR was `#93` (merging `dev` -> `main`, releasing `v0.2.13`, after commit `135f113` reverted PR #90's table generator changes).

## 2. Intended Execution Environments & Build Matrix

| Target / Preset | Hot-Path Backend | Compiler / Arch | Default FP Contraction | Stack Constraints | Verification Method |
|---|---|---|---|---|---|
| Default portable CMake (`libmorton-test`) | `m3D_e_sLUT` / `m3D_d_sLUT` (`morton.h:56-61`) | GCC 16.2.1 & Clang 23.1.5, x86-64 (`-O3`, SSE2 baseline) | N/A (integer-only Regime A) | Minimal (< 256 B/frame) | Native (`ctest` + FFI harness + pinned bench) |
| BMI2 / AVX2 (`libmorton-test-bmi2`) | `m3D_e_BMI` / `m3D_d_BMI` (`-march=haswell`) | GCC 16.2.1 & Clang 23.1.5, x86-64 AVX2+BMI2 | N/A (integer-only) | Minimal (< 256 B/frame) | Native (`ctest` + pinned bench) |
| Zen 2 (`libmorton-test-zen2`) | `m3D_e_BMI` (`-march=znver2`, microcoded PDEP on real Zen1/2) | GCC 16.2.1 & Clang 23.1.5, x86-64 | N/A (integer-only) | Minimal (< 256 B/frame) | Native build & test on Zen 4 host (Zen 1/2 timing not claimed) |
| AVX-512 BITALG (`libmorton-test-avx512`) | `m3D_e_BMI` (selected first due to `#if defined(__BMI2__) \|\| defined(__AVX2__)`) & `m3D_e_BITALG` tested directly | GCC 16.2.1 & Clang 23.1.5 (`-march=icelake-client`) | N/A (integer-only) | Minimal (< 256 B/frame) | Native build & run on Zen 4 (supports `avx512_bitalg`) |
| ARM64 Linux (`aarch64-linux-musl`) | `m3D_e_sLUT` / `m3D_e_magicbits` / batch NEON auto-vec | `zig c++ -target aarch64-linux-musl -O3` | N/A (integer-only) | Minimal (< 256 B/frame) | Emulated correctness via `qemu-aarch64-static` (no ARM speed claims) |
| Sanitizers (ASan + UBSan) | All 3D/2D scalar + batch paths | GCC 16.2.1 & Clang 23.1.5 (`-fsanitize=address,undefined`) | N/A (integer-only) | Standard | Native |

## 3. Configuration Options

| Option / Macro | Default | Effect on Output | Effect on Speed / Memory | Upstream Tests |
|---|---|---|---|---|
| Portable default (no ISA macros) | **Default** | Exact integer Morton code | Uses `m3D_e_sLUT` / `m3D_d_sLUT` (6 KB encode LUTs on LP64) | `libmorton-test` (`ctest`) |
| `__BMI2__` or `__AVX2__` | Off unless `-march=haswell` / `-mbmi2` / `/arch:AVX2` | Bit-identical on valid 10-bit/21-bit coords | Dispatches scalar `morton3D_*` to `_pdep_u32`/`_pdep_u64` (`m3D_e_BMI`) | `libmorton-test-bmi2` (`ctest`), `libmorton-test-zen2` |
| `__AVX512BITALG__` | Off unless `-march=icelake-client` / `/arch:AVX512` | Bit-identical on valid 10-bit/21-bit coords | Enables `m3D_e_BITALG` / `m3D_d_BITALG` | `libmorton-test-avx512` |
| `BUILD_TESTING` (CMake) | `ON` | None | Builds test targets | CI (`cmake.yml`) |
| C++ standard (`-std=c++11/14/17/20`) | Compiler default (C++11 minimum per `CMakeLists.txt`) | None | None | Verified across C++11/14/17/20 |

## 4. Shipped-Build Impact Truth Table

| Change | Default Portable (`-O3`, x86-64 / ARM64) | BMI2 / AVX2 (`-march=haswell`) | Direct `m3D_{e,d}_magicbits` Callers | Batch Callers (`morton3D_{32,64}_encode_batch`) |
|---|---|---|---|---|
| Cap `m3D_e_sLUT` & `m3D_e_LUT` loop iterations to surviving bytes `min(sizeof(coord), (sizeof(morton)*8 + 23)/24)` | **Executed directly** by `morton3D_32_encode` and `morton3D_64_encode` (eliminates 5 dead iterations / 15 dead LUT loads on LP64 where `sizeof(uint_fast16_t)==8`, `sizeof(uint_fast32_t)==8`) | Bypassed by `morton3D_*_encode` (uses `m3D_e_BMI`), **executed** by explicit `m3D_e_sLUT`/`m3D_e_LUT` callers | N/A | Used as portable fallback for 64-bit batch when no AVX2/BMI2 |
| `constexpr` typed masks + tag dispatch in `morton3D_SplitBy3bits` / `morton3D_GetThirdBits` (no non-const static arrays, no `reinterpret_cast` UB) | Eliminates mutable `.data` mask arrays in every TU including `morton3D.h` | Eliminates mutable `.data` mask arrays | **Executed directly**; fixes LP64 `uint32_t` silent-zero bug + enables constant folding & auto-vectorization | **Executed directly** by 32-bit/64-bit magicbits batch encoders |
| Dependency-free `morton3D_32_encode_batch` & `morton3D_64_encode_batch` | **Executed directly** (auto-vectorizes 32-bit to SSE2/NEON; 64-bit uses fast capped `sLUT` / magicbits) | **Executed directly** (32-bit auto-vectorizes to 8-wide AVX2 beating scalar `pdep`; 64-bit uses `pdep` when fast BMI2, AVX2 magicbits on Zen 1/2 or AVX2-without-BMI2) | Opt-in batch API | **Primary target** |

## 5. Numerical & Cross-Backend API Contract

- **Precision Regime:** **Regime A** — exact unsigned integer bit-interleaving (`0` bit / `0 LSB` error).
- **30-bit 3D Morton (`u32`):** For `x, y, z ∈ [0, 1023]`, bit `3*k` is `(x >> k) & 1`, bit `3*k+1` is `(y >> k) & 1`, bit `3*k+2` is `(z >> k) & 1` for `k = 0..9` (bits `30..31` are `0`).
- **63-bit 3D Morton (`u64`):** For `x, y, z ∈ [0, 2097151]`, bit `3*k` is `(x >> k) & 1`, bit `3*k+1` is `(y >> k) & 1`, bit `3*k+2` is `(z >> k) & 1` for `k = 0..20` (bit `63` is `0`).
- **Axis-order correspondence with `@rattle_dsp_proofs//dsp_core`:**
  `dsp_core::morton32_spec(a, b, c) = (expand2_u32(a) << 2) | (expand2_u32(b) << 1) | expand2_u32(c)`.
  `libmorton` places `x` at bit `0`, `y` at bit `1`, `z` at bit `2`, so:
  - `libmorton_32(x, y, z) ≡ dsp_core::morton32_spec(z, y, x)`
  - `libmorton_64(x, y, z) ≡ dsp_core::morton64_spec(z, y, x)`
- **Two References:**
  1. **Previous implementation (compatibility):** Unmodified `upstream/dev` (`135f113`) `m3D_e_sLUT`, `m3D_e_LUT`, `m3D_e_for`, `m3D_e_magicbits` (on `uint_fast*`), `m3D_d_magicbits` (on `uint_fast*`), and `m3D_e_BMI`.
  2. **Independent reference (accuracy):** Bit-by-bit reference interleaver (`for k in 0..bits`) with zero shared LUTs, masks, or intrinsics.
- **Known pre-existing defect documented:** On LP64 platforms (Linux x86-64, aarch64), `sizeof(uint_fast32_t) == 8`. Upstream `morton3D_SplitBy3bits<uint32_t, uint16_t>` and `morton3D_GetThirdBits<uint32_t, uint16_t>` perform `reinterpret_cast<const uint32_t*>(magicbit3D_masks32_encode)`, reading 32-bit strides across a 64-bit-element array (strict-aliasing UB + layout mismatch), causing `m3D_e_magicbits<uint32_t, uint16_t>(x, y, z)` to return `0` for all inputs. Replacing `magicbit3D_masks32_*` with `constexpr uint32_t` and removing `reinterpret_cast` fixes this while preserving exact compatibility on `uint_fast32_t`.

## 6. Stack Frame Budget

- All modified functions are header-only leaf inline helpers (`m3D_e_sLUT`, `m3D_e_LUT`, `morton3D_SplitBy3bits`, `morton3D_GetThirdBits`, `morton3D_{32,64}_encode_batch`).
- Target stack frame budget: `<= 256 bytes` (hard fail `> 4 KB` / `> 32 KB` growth per `TARGET_SHEET.md` §2). Audited via `g++ -O3 -fstack-usage` on wrapper TUs and `test/libmorton_test.cpp`.

## 7. Role of Rattle on Each Target

- **x86-64 Linux (`rattle-opt` branch):** Proved `#![total]`, `proved = True`, `0`-axiom Rattle crates (`base/` scalar + `opt/` AVX2 `u32x8` & `u64x4` batch) reusing `@rattle_dsp_proofs//dsp_core` with zero duplicates, exported via `liblibmorton_rattle.so` as a verified oracle and performance ceiling.
- **Upstream native C++ (`perf/morton3d-constexpr-magicbits` branch):** Clean, zero-Rattle, dependency-free header-only C++11/14/17/20 implementation verified across GCC, Clang, ASan+UBSan, `-fstack-usage`, and `zig c++` + `qemu-aarch64-static`. Rattle proofs cover only the separate `rattle_opt/` kernels, never the native C++ patch.
