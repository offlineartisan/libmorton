// Direct C++ FFI parity harness: verifies libmorton headers against proved
// Rattle kernels (`liblibmorton_rattle.so`) and an independent bit-interleaving oracle.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "libmorton/morton.h"
#include "libmorton_rattle.h"

static uint32_t independent_morton32(uint32_t x, uint32_t y, uint32_t z) {
    uint32_t r = 0;
    for (unsigned k = 0; k < 10; ++k) {
        r |= ((x >> k) & 1u) << (3u * k);
        r |= ((y >> k) & 1u) << (3u * k + 1u);
        r |= ((z >> k) & 1u) << (3u * k + 2u);
    }
    return r;
}

static uint64_t independent_morton64(uint64_t x, uint64_t y, uint64_t z) {
    uint64_t r = 0;
    for (unsigned k = 0; k < 21; ++k) {
        r |= ((x >> k) & 1ull) << (3u * k);
        r |= ((y >> k) & 1ull) << (3u * k + 1u);
        r |= ((z >> k) & 1ull) << (3u * k + 2u);
    }
    return r;
}

static uint64_t fnv1a_u32(const std::vector<uint32_t>& v) {
    uint64_t h = 14695981039346656037ull;
    for (uint32_t x : v) {
        for (int b = 0; b < 4; ++b) {
            h ^= (x >> (b * 8)) & 0xffu;
            h *= 1099511628211ull;
        }
    }
    return h;
}

static uint64_t fnv1a_u64(const std::vector<uint64_t>& v) {
    uint64_t h = 14695981039346656037ull;
    for (uint64_t x : v) {
        for (int b = 0; b < 8; ++b) {
            h ^= (x >> (b * 8)) & 0xffu;
            h *= 1099511628211ull;
        }
    }
    return h;
}

int main() {
    // 1. Test odd/boundary batch lengths (0, 1, 3, 4, 7, 8, 9, 15, 16, 17, 4096)
    const size_t lengths[] = {0, 1, 3, 4, 7, 8, 9, 15, 16, 17, 4096};
    uint64_t diffs32 = 0, diffs64 = 0;

    for (size_t n : lengths) {
        size_t alloc_n = (n == 0) ? 1 : n;
        std::vector<uint32_t> x32(alloc_n), y32(alloc_n), z32(alloc_n);
        std::vector<uint32_t> r_base32(alloc_n, 0xdeadbeefu), r_opt32(alloc_n, 0xdeadbeefu);
        std::vector<uint64_t> x64(alloc_n), y64(alloc_n), z64(alloc_n);
        std::vector<uint64_t> r_base64(alloc_n, 0xdeadbeefcafe0000ull), r_opt64(alloc_n, 0xdeadbeefcafe0000ull);

        uint64_t st = 0x9e3779b97f4a7c15ull ^ (n * 0x100000001b3ull);
        for (size_t i = 0; i < n; ++i) {
            st ^= st >> 12; st ^= st << 25; st ^= st >> 27;
            uint64_t r1 = st * 0x2545f4914f6cdd1dull;
            st ^= st >> 12; st ^= st << 25; st ^= st >> 27;
            uint64_t r2 = st * 0x2545f4914f6cdd1dull;
            st ^= st >> 12; st ^= st << 25; st ^= st >> 27;
            uint64_t r3 = st * 0x2545f4914f6cdd1dull;
            x32[i] = static_cast<uint32_t>(r1 & 0x3ffu);
            y32[i] = static_cast<uint32_t>(r2 & 0x3ffu);
            z32[i] = static_cast<uint32_t>(r3 & 0x3ffu);
            x64[i] = r1 & 0x1fffffull;
            y64[i] = r2 & 0x1fffffull;
            z64[i] = r3 & 0x1fffffull;
        }
        if (n >= 2) {
            x32[0] = 0; y32[0] = 0; z32[0] = 0;
            x32[n - 1] = 0x3ffu; y32[n - 1] = 0x3ffu; z32[n - 1] = 0x3ffu;
            x64[0] = 0; y64[0] = 0; z64[0] = 0;
            x64[n - 1] = 0x1fffffull; y64[n - 1] = 0x1fffffull; z64[n - 1] = 0x1fffffull;
        }

        libmorton_rattle_morton3d_32_encode_base(x32.data(), x32.size(), y32.data(), y32.size(), z32.data(), z32.size(), r_base32.data(), r_base32.size(), n);
        libmorton_rattle_morton3d_32_encode_opt(x32.data(), x32.size(), y32.data(), y32.size(), z32.data(), z32.size(), r_opt32.data(), r_opt32.size(), n);
        libmorton_rattle_morton3d_64_encode_base(x64.data(), x64.size(), y64.data(), y64.size(), z64.data(), z64.size(), r_base64.data(), r_base64.size(), n);
        libmorton_rattle_morton3d_64_encode_opt(x64.data(), x64.size(), y64.data(), y64.size(), z64.data(), z64.size(), r_opt64.data(), r_opt64.size(), n);

        for (size_t i = 0; i < n; ++i) {
            uint32_t ref32 = independent_morton32(x32[i], y32[i], z32[i]);
            uint32_t up32 = static_cast<uint32_t>(libmorton::morton3D_32_encode(x32[i], y32[i], z32[i]));
            if (r_base32[i] != ref32 || r_opt32[i] != ref32 || up32 != ref32) {
                ++diffs32;
                if (diffs32 <= 5) {
                    fprintf(stderr, "32-bit mismatch n=%zu i=%zu (%u,%u,%u): ref=%u up=%u base=%u opt=%u\n",
                            n, i, x32[i], y32[i], z32[i], ref32, up32, r_base32[i], r_opt32[i]);
                }
            }
            uint64_t ref64 = independent_morton64(x64[i], y64[i], z64[i]);
            uint64_t up64 = static_cast<uint64_t>(libmorton::morton3D_64_encode(x64[i], y64[i], z64[i]));
            if (r_base64[i] != ref64 || r_opt64[i] != ref64 || up64 != ref64) {
                ++diffs64;
                if (diffs64 <= 5) {
                    fprintf(stderr, "64-bit mismatch n=%zu i=%zu (%llu,%llu,%llu): ref=%llu up=%llu base=%llu opt=%llu\n",
                            n, i, (unsigned long long)x64[i], (unsigned long long)y64[i], (unsigned long long)z64[i],
                            (unsigned long long)ref64, (unsigned long long)up64, (unsigned long long)r_base64[i], (unsigned long long)r_opt64[i]);
                }
            }
        }
        if (n == 4096) {
            printf("digest32(4096)=0x%016llx digest64(4096)=0x%016llx\n",
                   (unsigned long long)fnv1a_u32(r_opt32), (unsigned long long)fnv1a_u64(r_opt64));
        }
    }

    // 2. Exhaustive 10-bit single-axis + 3D stride sweep for 32-bit Morton
    {
        const size_t N = 1024;
        std::vector<uint32_t> x(N), y(N), z(N), rb(N), ro(N);
        for (uint32_t a = 0; a < 1024; ++a) {
            x[a] = a; y[a] = (a * 37u) & 0x3ffu; z[a] = (1023u - a);
        }
        libmorton_rattle_morton3d_32_encode_base(x.data(), N, y.data(), N, z.data(), N, rb.data(), N, N);
        libmorton_rattle_morton3d_32_encode_opt(x.data(), N, y.data(), N, z.data(), N, ro.data(), N, N);
        for (size_t i = 0; i < N; ++i) {
            uint32_t ref = independent_morton32(x[i], y[i], z[i]);
            uint32_t up = static_cast<uint32_t>(libmorton::morton3D_32_encode(x[i], y[i], z[i]));
            if (rb[i] != ref || ro[i] != ref || up != ref) ++diffs32;
        }
    }

    printf("FFI parity: diffs32=%llu diffs64=%llu\n",
           (unsigned long long)diffs32, (unsigned long long)diffs64);
    return (diffs32 == 0 && diffs64 == 0) ? 0 : 1;
}
