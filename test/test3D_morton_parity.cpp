// Unit tests for 3D 30-bit (10-bit/axis) and 63-bit (21-bit/axis) Morton parity
// across fixed-width and uint_fast*_t types, scalar paths, and batch encoders.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include <libmorton/morton.h>

namespace {

uint32_t ref_encode32(uint32_t x, uint32_t y, uint32_t z) {
	uint32_t out = 0;
	for (unsigned k = 0; k < 10; ++k) {
		out |= ((x >> k) & 1u) << (3u * k);
		out |= ((y >> k) & 1u) << (3u * k + 1u);
		out |= ((z >> k) & 1u) << (3u * k + 2u);
	}
	return out;
}

uint64_t ref_encode64(uint64_t x, uint64_t y, uint64_t z) {
	uint64_t out = 0;
	for (unsigned k = 0; k < 21; ++k) {
		out |= ((x >> k) & 1ull) << (3u * k);
		out |= ((y >> k) & 1ull) << (3u * k + 1u);
		out |= ((z >> k) & 1ull) << (3u * k + 2u);
	}
	return out;
}

uint64_t xorshift64(uint64_t& state) {
	state ^= state >> 12;
	state ^= state << 25;
	state ^= state >> 27;
	return state * 0x2545f4914f6cdd1dull;
}

bool test_32bit_exhaustive_10bit() {
	// 1. Exhaustive over all 1024 values on each axis independently (verifies every bit pattern of SplitBy3/GetThirdBits)
	for (uint32_t a = 0; a < 1024u; ++a) {
		const uint16_t a16 = static_cast<uint16_t>(a);
		const uint32_t triples[4][3] = {
			{ a, 0u, 0u },
			{ 0u, a, 0u },
			{ 0u, 0u, a },
			{ a, (a * 37u + 13u) & 0x3ffu, 1023u - a }
		};
		for (int t = 0; t < 4; ++t) {
			const uint32_t x = triples[t][0], y = triples[t][1], z = triples[t][2];
			const uint32_t ref = ref_encode32(x, y, z);

			// Fixed-width uint32_t / uint16_t (catches LP64 uint_fast32_t vs uint32_t layout mismatches)
			const uint16_t x16 = static_cast<uint16_t>(x);
			const uint16_t y16 = static_cast<uint16_t>(y);
			const uint16_t z16 = static_cast<uint16_t>(z);
			if (libmorton::m3D_e_magicbits<uint32_t, uint16_t>(x16, y16, z16) != ref ||
				libmorton::m3D_e_sLUT<uint32_t, uint16_t>(x16, y16, z16) != ref ||
				libmorton::m3D_e_LUT<uint32_t, uint16_t>(x16, y16, z16) != ref) {
				std::fprintf(stderr, "FAIL 32-bit fixed-width encode (%u,%u,%u)\n", x, y, z);
				return false;
			}
			uint16_t dx16 = 0, dy16 = 0, dz16 = 0;
			libmorton::m3D_d_magicbits<uint32_t, uint16_t>(ref, dx16, dy16, dz16);
			if (dx16 != x16 || dy16 != y16 || dz16 != z16) {
				std::fprintf(stderr, "FAIL 32-bit fixed-width magicbits decode (%u,%u,%u)\n", x, y, z);
				return false;
			}

			// Fast-width uint_fast32_t / uint_fast16_t + default dispatch
			if (libmorton::morton3D_32_encode(x, y, z) != ref ||
				libmorton::m3D_e_magicbits<uint_fast32_t, uint_fast16_t>(x, y, z) != ref ||
				libmorton::m3D_e_sLUT<uint_fast32_t, uint_fast16_t>(x, y, z) != ref ||
				libmorton::m3D_e_LUT<uint_fast32_t, uint_fast16_t>(x, y, z) != ref) {
				std::fprintf(stderr, "FAIL 32-bit fast-width encode (%u,%u,%u)\n", x, y, z);
				return false;
			}
			uint_fast16_t dxf = 0, dyf = 0, dzf = 0;
			libmorton::m3D_d_magicbits<uint_fast32_t, uint_fast16_t>(ref, dxf, dyf, dzf);
			if (dxf != x || dyf != y || dzf != z) {
				std::fprintf(stderr, "FAIL 32-bit fast-width magicbits decode (%u,%u,%u)\n", x, y, z);
				return false;
			}
		}
		(void)a16;
	}

	// 2. Exhaustive 1024 x 1024 pair sweep with varying z covering every bit interaction
	std::vector<uint32_t> bx(1024), by(1024), bz(1024), bout_magic(1024), bout_api(1024);
	for (uint32_t x = 0; x < 1024u; ++x) {
		for (uint32_t y = 0; y < 1024u; ++y) {
			const uint32_t z = (x ^ (y * 17u + 3u)) & 0x3ffu;
			bx[y] = x;
			by[y] = y;
			bz[y] = z;
		}
		libmorton::m3D_e_magicbits_batch(bx.data(), by.data(), bz.data(), bout_magic.data(), 1024);
		libmorton::morton3D_32_encode_batch(bx.data(), by.data(), bz.data(), bout_api.data(), 1024);
		for (uint32_t y = 0; y < 1024u; ++y) {
			const uint32_t ref = ref_encode32(bx[y], by[y], bz[y]);
			if (bout_magic[y] != ref || bout_api[y] != ref) {
				std::fprintf(stderr, "FAIL 32-bit batch (%u,%u,%u)\n", bx[y], by[y], bz[y]);
				return false;
			}
		}
	}

	// 3. Odd / tail batch lengths (0, 1, 2, 3, 7, 8, 9, 15, 16, 17, 31, 33)
	const size_t lengths[] = { 0, 1, 2, 3, 7, 8, 9, 15, 16, 17, 31, 33 };
	uint64_t rng = 0x9e3779b97f4a7c15ull;
	for (size_t idx = 0; idx < sizeof(lengths) / sizeof(lengths[0]); ++idx) {
		const size_t n = lengths[idx];
		std::vector<uint32_t> x(n + 1), y(n + 1), z(n + 1), om(n + 1, 0xdeadbeefu), oa(n + 1, 0xdeadbeefu);
		for (size_t i = 0; i < n; ++i) {
			x[i] = static_cast<uint32_t>(xorshift64(rng) & 0x3ffu);
			y[i] = static_cast<uint32_t>(xorshift64(rng) & 0x3ffu);
			z[i] = static_cast<uint32_t>(xorshift64(rng) & 0x3ffu);
		}
		libmorton::m3D_e_magicbits_batch(x.data(), y.data(), z.data(), om.data(), n);
		libmorton::morton3D_32_encode_batch(x.data(), y.data(), z.data(), oa.data(), n);
		for (size_t i = 0; i < n; ++i) {
			const uint32_t ref = ref_encode32(x[i], y[i], z[i]);
			if (om[i] != ref || oa[i] != ref) {
				std::fprintf(stderr, "FAIL 32-bit tail batch n=%zu i=%zu\n", n, i);
				return false;
			}
		}
		if (om[n] != 0xdeadbeefu || oa[n] != 0xdeadbeefu) {
			std::fprintf(stderr, "FAIL 32-bit batch overwrote sentinel at n=%zu\n", n);
			return false;
		}
	}

	// 4. Verify sLUT / LUT high-bit behavior matches on uint_fast32_t (>10-bit values on LP64)
	const uint_fast16_t hi_vals[] = { 0, 1, 255, 256, 511, 512, 1023 };
	for (size_t i = 0; i < sizeof(hi_vals) / sizeof(hi_vals[0]); ++i) {
		const uint_fast32_t ref = ref_encode32(hi_vals[i], hi_vals[i], hi_vals[i]);
		if (libmorton::m3D_e_sLUT<uint_fast32_t, uint_fast16_t>(hi_vals[i], hi_vals[i], hi_vals[i]) != ref ||
			libmorton::m3D_e_LUT<uint_fast32_t, uint_fast16_t>(hi_vals[i], hi_vals[i], hi_vals[i]) != ref) {
			std::fprintf(stderr, "FAIL 32-bit boundary sLUT/LUT\n");
			return false;
		}
	}
	return true;
}

bool test_64bit_comprehensive_21bit() {
	// 1. All single bits, bit pairs, and boundary coordinates across the full 21-bit range
	std::vector<uint64_t> coords;
	coords.push_back(0ull);
	coords.push_back(0x1fffffull);
	coords.push_back(0x0aaaaau);
	coords.push_back(0x155555u);
	coords.push_back(0x0000ffu);
	coords.push_back(0x000100u);
	coords.push_back(0x00ffffu);
	coords.push_back(0x010000u);
	for (unsigned a = 0; a < 21; ++a) {
		coords.push_back(1ull << a);
		coords.push_back(0x1fffffull ^ (1ull << a));
		for (unsigned b = a + 1; b < 21; ++b) {
			coords.push_back((1ull << a) | (1ull << b));
		}
	}

	const size_t nc = coords.size();
	std::vector<uint64_t> bx(nc), by(nc), bz(nc), bom(nc), boa(nc);
	for (size_t i = 0; i < nc; ++i) {
		const uint64_t x = coords[i];
		const uint64_t y = coords[(i * 7 + 3) % nc];
		const uint64_t z = coords[(i * 13 + 5) % nc];
		bx[i] = x;
		by[i] = y;
		bz[i] = z;
		const uint64_t ref = ref_encode64(x, y, z);

		const uint32_t x32 = static_cast<uint32_t>(x);
		const uint32_t y32 = static_cast<uint32_t>(y);
		const uint32_t z32 = static_cast<uint32_t>(z);
		if (libmorton::morton3D_64_encode(x32, y32, z32) != ref ||
			libmorton::m3D_e_magicbits<uint64_t, uint32_t>(x32, y32, z32) != ref ||
			libmorton::m3D_e_sLUT<uint64_t, uint32_t>(x32, y32, z32) != ref ||
			libmorton::m3D_e_LUT<uint64_t, uint32_t>(x32, y32, z32) != ref ||
			libmorton::m3D_e_magicbits<uint_fast64_t, uint_fast32_t>(x, y, z) != ref ||
			libmorton::m3D_e_sLUT<uint_fast64_t, uint_fast32_t>(x, y, z) != ref ||
			libmorton::m3D_e_LUT<uint_fast64_t, uint_fast32_t>(x, y, z) != ref) {
			std::fprintf(stderr, "FAIL 64-bit scalar encode i=%zu (%llu,%llu,%llu)\n",
				i, (unsigned long long)x, (unsigned long long)y, (unsigned long long)z);
			return false;
		}
		uint32_t dx32 = 0, dy32 = 0, dz32 = 0;
		libmorton::m3D_d_magicbits<uint64_t, uint32_t>(ref, dx32, dy32, dz32);
		if (dx32 != x32 || dy32 != y32 || dz32 != z32) {
			std::fprintf(stderr, "FAIL 64-bit fixed-width magicbits decode i=%zu\n", i);
			return false;
		}
		uint_fast32_t dxf = 0, dyf = 0, dzf = 0;
		libmorton::m3D_d_magicbits<uint_fast64_t, uint_fast32_t>(ref, dxf, dyf, dzf);
		if (dxf != x || dyf != y || dzf != z) {
			std::fprintf(stderr, "FAIL 64-bit fast-width magicbits decode i=%zu\n", i);
			return false;
		}
	}

	libmorton::m3D_e_magicbits_batch(bx.data(), by.data(), bz.data(), bom.data(), nc);
	libmorton::morton3D_64_encode_batch(bx.data(), by.data(), bz.data(), boa.data(), nc);
	for (size_t i = 0; i < nc; ++i) {
		const uint64_t ref = ref_encode64(bx[i], by[i], bz[i]);
		if (bom[i] != ref || boa[i] != ref) {
			std::fprintf(stderr, "FAIL 64-bit structured batch i=%zu\n", i);
			return false;
		}
	}

	// 2. 100,000 deterministic pseudo-random 21-bit triples + odd tail lengths
	const size_t nr = 100000;
	std::vector<uint64_t> rx(nr), ry(nr), rz(nr), rom(nr), roa(nr);
	uint64_t rng = 0x123456789abcdef0ull;
	for (size_t i = 0; i < nr; ++i) {
		rx[i] = xorshift64(rng) & 0x1fffffull;
		ry[i] = xorshift64(rng) & 0x1fffffull;
		rz[i] = xorshift64(rng) & 0x1fffffull;
	}
	libmorton::m3D_e_magicbits_batch(rx.data(), ry.data(), rz.data(), rom.data(), nr);
	libmorton::morton3D_64_encode_batch(rx.data(), ry.data(), rz.data(), roa.data(), nr);
	for (size_t i = 0; i < nr; ++i) {
		const uint64_t ref = ref_encode64(rx[i], ry[i], rz[i]);
		if (rom[i] != ref || roa[i] != ref) {
			std::fprintf(stderr, "FAIL 64-bit random batch i=%zu\n", i);
			return false;
		}
		if (libmorton::m3D_e_sLUT<uint_fast64_t, uint_fast32_t>(rx[i], ry[i], rz[i]) != ref) {
			std::fprintf(stderr, "FAIL 64-bit random sLUT i=%zu\n", i);
			return false;
		}
	}

	const size_t tails[] = { 0, 1, 2, 3, 4, 5, 7, 8, 9, 15, 17 };
	for (size_t t = 0; t < sizeof(tails) / sizeof(tails[0]); ++t) {
		const size_t n = tails[t];
		std::vector<uint64_t> om(n + 1, 0xdeadbeefcafe0000ull), oa(n + 1, 0xdeadbeefcafe0000ull);
		libmorton::m3D_e_magicbits_batch(rx.data(), ry.data(), rz.data(), om.data(), n);
		libmorton::morton3D_64_encode_batch(rx.data(), ry.data(), rz.data(), oa.data(), n);
		for (size_t i = 0; i < n; ++i) {
			const uint64_t ref = ref_encode64(rx[i], ry[i], rz[i]);
			if (om[i] != ref || oa[i] != ref) {
				std::fprintf(stderr, "FAIL 64-bit tail batch n=%zu i=%zu\n", n, i);
				return false;
			}
		}
		if (om[n] != 0xdeadbeefcafe0000ull || oa[n] != 0xdeadbeefcafe0000ull) {
			std::fprintf(stderr, "FAIL 64-bit batch overwrote sentinel at n=%zu\n", n);
			return false;
		}
	}
	return true;
}

} // namespace

int main() {
	if (!test_32bit_exhaustive_10bit()) {
		return 1;
	}
	if (!test_64bit_comprehensive_21bit()) {
		return 1;
	}
	std::printf("PASS: 3D Morton 32-bit (exhaustive 10-bit) and 64-bit (comprehensive 21-bit) parity\n");
	return 0;
}
