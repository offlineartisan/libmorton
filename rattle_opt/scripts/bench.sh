#!/usr/bin/env bash
# Pinned CPU-0 multi-arm benchmark:
#   1. upstream-shipped  (upstream/dev @ 135f113)
#   2. native-backport   (perf/morton3d-constexpr-magicbits)
#   3. rattle-base       (FFI via liblibmorton_rattle.so, proved scalar)
#   4. rattle-opt        (FFI via liblibmorton_rattle.so, proved AVX2 u32x8/u64x4)
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
RATTLE_OPT="$REPO_ROOT/rattle_opt"
DISK_CACHE="${RATTLE_BAZEL_DISK_CACHE:-$HOME/.cache/rattle-bazel-disk-cache}"
WORK="$(mktemp -d "${TMPDIR:-/tmp}/libmorton-bench.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT

TOPIC_REF="${1:-perf/morton3d-constexpr-magicbits}"
BASE_REF="${2:-upstream/dev}"

mkdir -p "$WORK/up_inc/libmorton" "$WORK/opt_inc/libmorton"
for f in morton.h morton2D.h morton2D_LUTs.h morton3D.h morton3D_LUTs.h morton_AVX512BITALG.h morton_BMI.h morton_common.h; do
    git -C "$REPO_ROOT" show "${BASE_REF}:include/libmorton/$f" > "$WORK/up_inc/libmorton/$f"
    git -C "$REPO_ROOT" show "${TOPIC_REF}:include/libmorton/$f" > "$WORK/opt_inc/libmorton/$f"
done

# Ensure liblibmorton_rattle.so is built
(cd "$RATTLE_OPT" && bazel build --disk_cache="$DISK_CACHE" //:liblibmorton_rattle.so >/dev/null && bazel shutdown >/dev/null 2>&1 || true)
cp -f "$RATTLE_OPT/bazel-bin/liblibmorton_rattle.so" "$WORK/"

cat > "$WORK/bench.cpp" <<'EOF'
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <vector>
#include <libmorton/morton.h>
#ifdef WITH_RATTLE
#include "libmorton_rattle.h"
#endif

using namespace libmorton;

__attribute__((noinline))
static void run_e32_default(const uint_fast16_t* x, const uint_fast16_t* y, const uint_fast16_t* z, uint_fast32_t* out, size_t n) {
    for (size_t i = 0; i < n; ++i) out[i] = morton3D_32_encode(x[i], y[i], z[i]);
}
__attribute__((noinline))
static void run_e64_default(const uint_fast32_t* x, const uint_fast32_t* y, const uint_fast32_t* z, uint_fast64_t* out, size_t n) {
    for (size_t i = 0; i < n; ++i) out[i] = morton3D_64_encode(x[i], y[i], z[i]);
}
#ifdef HAS_BATCH
__attribute__((noinline))
static void run_e32_batch(const uint32_t* x, const uint32_t* y, const uint32_t* z, uint32_t* out, size_t n) {
    morton3D_32_encode_batch(x, y, z, out, n);
}
__attribute__((noinline))
static void run_e64_batch(const uint64_t* x, const uint64_t* y, const uint64_t* z, uint64_t* out, size_t n) {
    morton3D_64_encode_batch(x, y, z, out, n);
}
#else
__attribute__((noinline))
static void run_e32_batch(const uint32_t* x, const uint32_t* y, const uint32_t* z, uint32_t* out, size_t n) {
    for (size_t i = 0; i < n; ++i) out[i] = static_cast<uint32_t>(morton3D_32_encode(x[i], y[i], z[i]));
}
__attribute__((noinline))
static void run_e64_batch(const uint64_t* x, const uint64_t* y, const uint64_t* z, uint64_t* out, size_t n) {
    for (size_t i = 0; i < n; ++i) out[i] = static_cast<uint64_t>(morton3D_64_encode(x[i], y[i], z[i]));
}
#endif

template <class F>
static double median_us(F fn, int rounds, int inner) {
    for (int w = 0; w < 5; ++w) fn();
    std::vector<double> ts;
    ts.reserve(rounds);
    for (int r = 0; r < rounds; ++r) {
        auto t0 = std::chrono::steady_clock::now();
        for (int k = 0; k < inner; ++k) fn();
        auto t1 = std::chrono::steady_clock::now();
        ts.push_back(std::chrono::duration<double, std::micro>(t1 - t0).count() / static_cast<double>(inner));
    }
    std::sort(ts.begin(), ts.end());
    return ts[ts.size() / 2];
}

int main() {
    const size_t N = 4096;
    const int rounds = 25, inner = 200;
    std::vector<uint_fast16_t> xf16(N), yf16(N), zf16(N);
    std::vector<uint_fast32_t> xf32(N), yf32(N), zf32(N), of32(N);
    std::vector<uint_fast64_t> of64(N);
    std::vector<uint32_t> xu32(N), yu32(N), zu32(N), ou32(N);
    std::vector<uint64_t> xu64(N), yu64(N), zu64(N), ou64(N);
    uint64_t st = 0x123456789abcdef0ull;
    for (size_t i = 0; i < N; ++i) {
        st ^= st >> 12; st ^= st << 25; st ^= st >> 27; uint64_t a = st * 0x2545f4914f6cdd1dull;
        st ^= st >> 12; st ^= st << 25; st ^= st >> 27; uint64_t b = st * 0x2545f4914f6cdd1dull;
        st ^= st >> 12; st ^= st << 25; st ^= st >> 27; uint64_t c = st * 0x2545f4914f6cdd1dull;
        xf16[i] = a & 0x3ff; yf16[i] = b & 0x3ff; zf16[i] = c & 0x3ff;
        xf32[i] = a & 0x1fffff; yf32[i] = b & 0x1fffff; zf32[i] = c & 0x1fffff;
        xu32[i] = static_cast<uint32_t>(xf16[i]); yu32[i] = static_cast<uint32_t>(yf16[i]); zu32[i] = static_cast<uint32_t>(zf16[i]);
        xu64[i] = xf32[i]; yu64[i] = yf32[i]; zu64[i] = zf32[i];
    }
    volatile uint64_t sink = 0;
    double e32 = median_us([&]{ run_e32_default(xf16.data(), yf16.data(), zf16.data(), of32.data(), N); sink ^= of32[N-1]; }, rounds, inner);
    double e64 = median_us([&]{ run_e64_default(xf32.data(), yf32.data(), zf32.data(), of64.data(), N); sink ^= of64[N-1]; }, rounds, inner);
    double b32 = median_us([&]{ run_e32_batch(xu32.data(), yu32.data(), zu32.data(), ou32.data(), N); sink ^= ou32[N-1]; }, rounds, inner);
    double b64 = median_us([&]{ run_e64_batch(xu64.data(), yu64.data(), zu64.data(), ou64.data(), N); sink ^= ou64[N-1]; }, rounds, inner);
    printf("  morton3D_32_encode=%7.3f us | morton3D_64_encode=%7.3f us | batch32=%7.3f us | batch64=%7.3f us\n",
           e32, e64, b32, b64);
#ifdef WITH_RATTLE
    double rb32 = median_us([&]{ libmorton_rattle_morton3d_32_encode_base(xu32.data(), N, yu32.data(), N, zu32.data(), N, ou32.data(), N, N); sink ^= ou32[N-1]; }, rounds, inner);
    double ro32 = median_us([&]{ libmorton_rattle_morton3d_32_encode_opt(xu32.data(), N, yu32.data(), N, zu32.data(), N, ou32.data(), N, N); sink ^= ou32[N-1]; }, rounds, inner);
    double rb64 = median_us([&]{ libmorton_rattle_morton3d_64_encode_base(xu64.data(), N, yu64.data(), N, zu64.data(), N, ou64.data(), N, N); sink ^= ou64[N-1]; }, rounds, inner);
    double ro64 = median_us([&]{ libmorton_rattle_morton3d_64_encode_opt(xu64.data(), N, yu64.data(), N, zu64.data(), N, ou64.data(), N, N); sink ^= ou64[N-1]; }, rounds, inner);
    printf("  rattle_base32=%7.3f us | rattle_opt32=%7.3f us | rattle_base64=%7.3f us | rattle_opt64=%7.3f us\n",
           rb32, ro32, rb64, ro64);
#endif
    return 0;
}
EOF

echo "CPU: $(lscpu | awk -F: '/Model name/{gsub(/^[ \t]+/,"",$2); print $2; exit}')"
echo "N=4096, pinned CPU-0 (taskset -c 0), median of 25 rounds x 200 iterations:"
for cfg in "g++:-O3" "g++:-O3 -march=haswell" "clang++:-O3" "clang++:-O3 -march=haswell"; do
    comp="${cfg%%:*}"
    flags="${cfg#*:}"
    echo "=== $comp $flags ==="
    $comp $flags -std=c++17 -I"$WORK/up_inc" "$WORK/bench.cpp" -o "$WORK/b_up"
    $comp $flags -std=c++17 -DHAS_BATCH -DWITH_RATTLE -I"$WORK/opt_inc" -I"$RATTLE_OPT/include" "$WORK/bench.cpp" \
        -L"$WORK" -Wl,-rpath,"$WORK" -llibmorton_rattle -o "$WORK/b_opt"
    printf "  [upstream-shipped] "
    taskset -c 0 "$WORK/b_up"
    printf "  [native+rattle]    "
    taskset -c 0 "$WORK/b_opt"
done
