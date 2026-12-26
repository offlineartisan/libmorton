// Pinned CPU-0 benchmark comparing libmorton C++ encode paths vs Rattle FFI (base & opt).
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "libmorton/morton.h"
#include "libmorton_rattle.h"

__attribute__((noinline))
static void cpp_morton32_loop(const uint32_t* x, const uint32_t* y, const uint32_t* z, uint32_t* out, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        out[i] = static_cast<uint32_t>(libmorton::morton3D_32_encode(x[i], y[i], z[i]));
    }
}

__attribute__((noinline))
static void cpp_morton64_loop(const uint64_t* x, const uint64_t* y, const uint64_t* z, uint64_t* out, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        out[i] = static_cast<uint64_t>(libmorton::morton3D_64_encode(x[i], y[i], z[i]));
    }
}

template <class F>
static double median_us(F fn, int rounds = 25, int inner = 200) {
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
    std::vector<uint32_t> x32(N), y32(N), z32(N), o32(N);
    std::vector<uint64_t> x64(N), y64(N), z64(N), o64(N);
    uint64_t st = 0x123456789abcdef0ull;
    for (size_t i = 0; i < N; ++i) {
        st ^= st >> 12; st ^= st << 25; st ^= st >> 27;
        x32[i] = static_cast<uint32_t>((st * 0x2545f4914f6cdd1dull) & 0x3ffu);
        x64[i] = (st * 0x2545f4914f6cdd1dull) & 0x1fffffull;
        st ^= st >> 12; st ^= st << 25; st ^= st >> 27;
        y32[i] = static_cast<uint32_t>((st * 0x2545f4914f6cdd1dull) & 0x3ffu);
        y64[i] = (st * 0x2545f4914f6cdd1dull) & 0x1fffffull;
        st ^= st >> 12; st ^= st << 25; st ^= st >> 27;
        z32[i] = static_cast<uint32_t>((st * 0x2545f4914f6cdd1dull) & 0x3ffu);
        z64[i] = (st * 0x2545f4914f6cdd1dull) & 0x1fffffull;
    }

    volatile uint64_t sink = 0;
    double cpp32 = median_us([&] { cpp_morton32_loop(x32.data(), y32.data(), z32.data(), o32.data(), N); sink ^= o32[N - 1]; });
    double rb32  = median_us([&] { libmorton_rattle_morton3d_32_encode_base(x32.data(), N, y32.data(), N, z32.data(), N, o32.data(), N, N); sink ^= o32[N - 1]; });
    double ro32  = median_us([&] { libmorton_rattle_morton3d_32_encode_opt(x32.data(), N, y32.data(), N, z32.data(), N, o32.data(), N, N); sink ^= o32[N - 1]; });

    double cpp64 = median_us([&] { cpp_morton64_loop(x64.data(), y64.data(), z64.data(), o64.data(), N); sink ^= o64[N - 1]; });
    double rb64  = median_us([&] { libmorton_rattle_morton3d_64_encode_base(x64.data(), N, y64.data(), N, z64.data(), N, o64.data(), N, N); sink ^= o64[N - 1]; });
    double ro64  = median_us([&] { libmorton_rattle_morton3d_64_encode_opt(x64.data(), N, y64.data(), N, z64.data(), N, o64.data(), N, N); sink ^= o64[N - 1]; });

    printf("N=%zu (median us, 25 rounds x 200):\n", N);
    printf("  32-bit: cpp_loop=%.3f us | rattle_base=%.3f us | rattle_opt=%.3f us (%.2fx vs cpp_loop)\n",
           cpp32, rb32, ro32, cpp32 / ro32);
    printf("  64-bit: cpp_loop=%.3f us | rattle_base=%.3f us | rattle_opt=%.3f us (%.2fx vs cpp_loop)\n",
           cpp64, rb64, ro64, cpp64 / ro64);
    return 0;
}
