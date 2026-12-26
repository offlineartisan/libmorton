> **AI disclosure:** AI agents wrote this patch, its tests and this description, working under my direction.

Default 3D Morton encoding gets 2.5x faster on Linux with GCC `-O3` and no API change. The new zero-dependency batch helpers run up to 7.0x faster on 32-bit inputs, and 1.7x to 2.8x faster than scalar BMI2 `pdep` under `-march=haswell`.

## What users get

We measured on Linux x86-64 with an AMD Ryzen 9 7900X3D pinned to CPU 0 (`taskset -c 0`). Each row reports the median of 25 rounds of 200 calls over `N = 4096` deterministic 3D coordinate triples (`-std=c++17`):

| Build (backend) | Workload (`N = 4096`) | Upstream (`dev`) | This patch | Speedup |
|---|---|---:|---:|---:|
| `g++ 16.2.1 -O3` (default `m3D_e_sLUT`) | `morton3D_32_encode` loop | 19.49 us | 7.49 us | 2.60x |
| `g++ 16.2.1 -O3` (default `m3D_e_sLUT`) | `morton3D_64_encode` loop | 19.51 us | 7.68 us | 2.54x |
| `g++ 16.2.1 -O3` (SSE2 auto-vec) | `morton3D_32_encode_batch` vs upstream loop | 19.31 us | 2.73 us | 7.09x |
| `g++ 16.2.1 -O3` (default `m3D_e_sLUT`) | `morton3D_64_encode_batch` vs upstream loop | 31.80 us | 7.75 us | 4.10x |
| `clang++ 23.1.5 -O3` (default `m3D_e_sLUT`) | `morton3D_32_encode` loop | 12.89 us | 12.83 us | 1.00x |
| `clang++ 23.1.5 -O3` (default `m3D_e_sLUT`) | `morton3D_64_encode` loop | 12.64 us | 13.16 us | 0.96x |
| `clang++ 23.1.5 -O3` (SSE2 auto-vec) | `morton3D_32_encode_batch` vs upstream loop | 8.37 us | 4.50 us | 1.86x |
| `g++ 16.2.1 -O3 -march=haswell` (AVX2 vs BMI2 `pdep`) | `morton3D_32_encode_batch` vs upstream loop | 3.99 us | 1.44 us | 2.78x |
| `clang++ 23.1.5 -O3 -march=haswell` (AVX2 vs BMI2 `pdep`) | `morton3D_32_encode_batch` vs upstream loop | 2.88 us | 1.66 us | 1.74x |

Small L1-hot inputs (`N = 64`) show 2.56x on GCC `-O3` default `morton3D_32_encode` and 7.23x on `morton3D_32_encode_batch`. Large inputs (`N = 65536`) show 2.53x on GCC `-O3` default, 3.40x on portable batch, and 2.55x over BMI2.

Who sees no change or a difference:
- On `clang++ -O3`, Clang already drops the dead upper shifts in `m3D_e_sLUT`. Existing scalar `morton3D_32_encode` and `morton3D_64_encode` callers see no change (0.96x to 1.00x, within noise).
- On `-march=haswell`, scalar `morton3D_32_encode` and `morton3D_64_encode` still dispatch to `m3D_e_BMI`. `morton3D_64_encode_batch` uses `m3D_e_BMI` on fast-BMI2 targets and AVX2 magicbits on `__znver1__` or `__znver2__`. We did not benchmark real Zen 1 or Zen 2 hardware.
- On LP64 systems, `m3D_e_magicbits<uint32_t, uint16_t>` and `m3D_d_magicbits<uint32_t, uint16_t>` previously returned `0`. That happened because `magicbit3D_masks32_*` used 8-byte `uint_fast32_t` elements cast to `uint32_t*`. Those calls now return the right Morton codes.

Cost (`g++ 16.2.1 -O3 -std=c++17`, minimal linked binary calling `morton3D_{32,64}_encode` and `m3D_{e,d}_magicbits`):
- Linked size (`size`): `.text` shrinks from 9306 B to 8818 B (-488 B). `.data` (632 B) and `.bss` (8 B) stay flat.
- Runtime helpers (`nm -u`): 0 new undefined symbols.
- Stack (`-fstack-usage`): scalar functions stay at 8 to 24 B. `main` drops from 80 B to 64 B. New batch functions use 8 to 56 B.
- Code delta: +162/-26 lines in `include/libmorton/morton3D.h` and `include/libmorton/morton.h`, plus `test/test3D_morton_parity.cpp`. Zero external dependencies.

## What changed

- `include/libmorton/morton3D.h`:
  - Cap the byte loop in `m3D_e_sLUT` and `m3D_e_LUT` to `min(sizeof(coord), (sizeof(morton) * 8 + 23) / 24)`. Each step shifts `answer` left by 24 bits. At most 2 bytes survive in 32-bit `morton`, and 3 bytes survive in 64-bit `morton`. On LP64 where `sizeof(uint_fast16_t) == 8`, GCC emitted 5 dead iterations (15 dead LUT loads). Default `morton3D_32_encode` and `morton3D_64_encode` reach this path.
  - Change `magicbit3D_masks{32,64}_{encode,decode}` to `static constexpr uint{32,64}_t` arrays. Dispatch `morton3D_SplitBy3bits` and `morton3D_GetThirdBits` via C++11 tag specialization (`detail::morton3D_magicbits<Is64>`). This removes `reinterpret_cast` strict-aliasing UB and fixes `uint32_t` calls on LP64. `m3D_e_magicbits`, `m3D_d_magicbits`, and the batch functions reach this path.
  - Add `m3D_e_magicbits_batch` overloads for contiguous `uint32_t` and `uint64_t` coordinate arrays. Compilers auto-vectorize these loops to SSE2, AVX2, or NEON.
- `include/libmorton/morton.h`:
  - Add `morton3D_32_encode_batch` (calls `m3D_e_magicbits_batch`). Add `morton3D_64_encode_batch` (calls `m3D_e_BMI` on fast BMI2, `m3D_e_magicbits_batch` on AVX2/Zen 1-2, and capped `m3D_e_sLUT` otherwise).
- `test/test3D_morton_parity.cpp` and `test/CMakeLists.txt`:
  - Add `libmorton-test-3d-parity` and `libmorton-test-3d-parity-bmi2`. They check exhaustive 10-bit 32-bit parity and full-range 21-bit 64-bit parity across fixed-width types, `uint_fast*_t`, scalar paths, and batch encoders.

## Testing

> **Parity scope:** "bit-exact", "0 ULP", "0 LSB" and similar wording here means our tests found no differences on x86-64 Linux (AMD Ryzen 9 7900X3D) and ARM64 Linux under `qemu-aarch64-static`, with the compilers and flags we used. We have not tested other architectures.

Targets covered:
- **x86-64 Linux (run):** GCC 16.2.1 and Clang 23.1.5 Release CMake builds pass `ctest` (4/4 on each). We also built and ran `libmorton-test-avx512` and `libmorton-test-zen2`.
- **C++11/14/17/20 and sanitizers (run):** `test3D_morton_parity.cpp` passes `-Wall -Wextra -Wpedantic -Werror` across `c++11`, `c++14`, `c++17`, and `c++20` on GCC and Clang. It also passes `-fsanitize=address,undefined` on both portable and `-march=haswell` builds.
- **ARM64 Linux (run under emulation, correctness only):** Cross-compiled with `zig c++ -target aarch64-linux-musl -O3 -std=c++17 -Wall -Wextra -Wpedantic -Werror` and run under `qemu-aarch64-static`. `test3D_morton_parity.cpp` passes, and binary output comparison against unmodified `dev` shows 0 differences across 16,384 `uint64_t` values. No ARM speed claims are made.
- **Windows, macOS, MSVC, and 32-bit:** Not tested.

Rerun locally:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

No outputs changed on `uint_fast*` scalar APIs relative to unmodified `dev`. On LP64, `m3D_e_magicbits<uint32_t, uint16_t>` and `m3D_d_magicbits<uint32_t, uint16_t>` previously returned `0`. They now match the independent bit-by-bit reference with 0 differences across all 10-bit inputs.

## Proof

> **Proof scope:** the proofs cover our separate Rattle kernels, not this patch.

Separately, we wrote and proved Rattle scalar (`morton3d_32_encode_base`, `morton3d_64_encode_base`) and AVX2 (`morton3d_32_encode_opt` `u32x8`, `morton3d_64_encode_opt` `u64x4`) batch encoders reusing `@rattle_dsp_proofs//dsp_core`. The proofs show exact bit-for-bit (`0 LSB`) agreement between vectorized and scalar models with 0 axioms. The `rattle-opt` proof branch is local and not published. Locally, `bazel test @rattle_dsp_proofs//dsp_core:dsp_core_test //base/... //opt/...` checks it.
