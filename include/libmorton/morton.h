#pragma once

// This file will always contain inline functions which point to the fastest Morton encoding/decoding implementation
// IF you just want to use the fastest method to encode/decode morton codes, include this header.

// If you want to experiment with alternative methods (which might be slower, all depending on hardware / your data set)
// check the individual headers below.

#include "morton2D.h"
#include "morton3D.h"

#if defined(__BMI2__) || defined(__AVX2__)
#include "morton_BMI.h"
#elif defined(__AVX512BITALG__)
#include "morton_AVX512BITALG.h"
#endif

namespace libmorton {
	// Functions under this are stubs which will always point to fastest implementation at the moment
	//-----------------------------------------------------------------------------------------------

	// ENCODING
#if defined(__BMI2__) || defined(__AVX2__)
	inline uint_fast32_t morton2D_32_encode(const uint_fast16_t x, const uint_fast16_t y) {
		return m2D_e_BMI<uint_fast32_t, uint_fast16_t>(x, y);
	}
	inline uint_fast64_t morton2D_64_encode(const uint_fast32_t x, const uint_fast32_t y) {
		return m2D_e_BMI<uint_fast64_t, uint_fast32_t>(x, y);
	}
	inline uint_fast32_t morton3D_32_encode(const uint_fast16_t x, const uint_fast16_t y, const uint_fast16_t z) {
		return m3D_e_BMI<uint_fast32_t, uint_fast16_t>(x, y, z);
	}
	inline uint_fast64_t morton3D_64_encode(const uint_fast32_t x, const uint_fast32_t y, const uint_fast32_t z) {
		return m3D_e_BMI<uint_fast64_t, uint_fast32_t>(x, y, z);
	}
#elif defined(__AVX512BITALG__)
	inline uint_fast32_t morton2D_32_encode(const uint_fast16_t x, const uint_fast16_t y) {
		return m2D_e_BITALG<uint_fast32_t, uint_fast16_t>(x, y);
	}
	inline uint_fast64_t morton2D_64_encode(const uint_fast32_t x, const uint_fast32_t y) {
		return m2D_e_BITALG<uint_fast64_t, uint_fast32_t>(x, y);
	}
	inline uint_fast32_t morton3D_32_encode(const uint_fast16_t x, const uint_fast16_t y, const uint_fast16_t z) {
		return m3D_e_BITALG<uint_fast32_t, uint_fast16_t>(x, y, z);
	}
	inline uint_fast64_t morton3D_64_encode(const uint_fast32_t x, const uint_fast32_t y, const uint_fast32_t z) {
		return m3D_e_BITALG<uint_fast64_t, uint_fast32_t>(x, y, z);
	}
#else
	inline uint_fast32_t morton2D_32_encode(const uint_fast16_t x, const uint_fast16_t y) {
		return m2D_e_magicbits_combined(x, y);
	}
	inline uint_fast64_t morton2D_64_encode(const uint_fast32_t x, const uint_fast32_t y) {
		return m2D_e_sLUT<uint_fast64_t, uint_fast32_t>(x, y);
	}
	inline uint_fast32_t morton3D_32_encode(const uint_fast16_t x, const uint_fast16_t y, const uint_fast16_t z) {
		return m3D_e_sLUT<uint_fast32_t, uint_fast16_t>(x, y, z);
	}
	inline uint_fast64_t morton3D_64_encode(const uint_fast32_t x, const uint_fast32_t y, const uint_fast32_t z) {
		return m3D_e_sLUT<uint_fast64_t, uint_fast32_t>(x, y, z);
	}
#endif

	// BATCH ENCODING (3D)
	// Encodes `count` coordinate triples (x[i], y[i], z[i]) into out[i].
	// 32-bit expects 10-bit coordinates (< 1024); 64-bit expects 21-bit coordinates (< 2097152).
	// `out` must not overlap `x`, `y`, or `z`.
	inline void morton3D_32_encode_batch(
		const uint32_t* x, const uint32_t* y, const uint32_t* z,
		uint32_t* out, const size_t count) {
		m3D_e_magicbits_batch(x, y, z, out, count);
	}

	inline void morton3D_64_encode_batch(
		const uint64_t* x, const uint64_t* y, const uint64_t* z,
		uint64_t* out, const size_t count) {
#if defined(__BMI2__) && !defined(__znver1__) && !defined(__znver2__)
		for (size_t i = 0; i < count; ++i) {
			out[i] = m3D_e_BMI<uint64_t, uint64_t>(x[i], y[i], z[i]);
		}
#elif defined(__AVX2__)
		m3D_e_magicbits_batch(x, y, z, out, count);
#else
		for (size_t i = 0; i < count; ++i) {
			out[i] = m3D_e_sLUT<uint64_t, uint64_t>(x[i], y[i], z[i]);
		}
#endif
	}

	// DECODING

#if defined(__BMI2__) || defined(__AVX2__)
	inline void morton2D_32_decode(const uint_fast32_t morton, uint_fast16_t& x, uint_fast16_t& y) {
		m2D_d_BMI<uint_fast32_t, uint_fast16_t>(morton, x, y);
	}
	inline void morton2D_64_decode(const uint_fast64_t morton, uint_fast32_t& x, uint_fast32_t& y) {
		m2D_d_BMI<uint_fast64_t, uint_fast32_t>(morton, x, y);
	}
	inline void morton3D_32_decode(const uint_fast32_t morton, uint_fast16_t& x, uint_fast16_t& y, uint_fast16_t& z) {
		m3D_d_BMI<uint_fast32_t, uint_fast16_t>(morton, x, y, z);
	}
	inline void morton3D_64_decode(const uint_fast64_t morton, uint_fast32_t& x, uint_fast32_t& y, uint_fast32_t& z) {
		m3D_d_BMI<uint_fast64_t, uint_fast32_t>(morton, x, y, z);
	}
#elif defined(__AVX512BITALG__)
	inline void morton2D_32_decode(const uint_fast32_t morton, uint_fast16_t& x, uint_fast16_t& y) {
		m2D_d_BITALG<uint_fast32_t, uint_fast16_t>(morton, x, y);
	}
	inline void morton2D_64_decode(const uint_fast64_t morton, uint_fast32_t& x, uint_fast32_t& y) {
		m2D_d_BITALG<uint_fast64_t, uint_fast32_t>(morton, x, y);
	}
	inline void morton3D_32_decode(const uint_fast32_t morton, uint_fast16_t& x, uint_fast16_t& y, uint_fast16_t& z) {
		m3D_d_BITALG<uint_fast32_t, uint_fast16_t>(morton, x, y, z);
	}
	inline void morton3D_64_decode(const uint_fast64_t morton, uint_fast32_t& x, uint_fast32_t& y, uint_fast32_t& z) {
		m3D_d_BITALG<uint_fast64_t, uint_fast32_t>(morton, x, y, z);
}
#else
	inline void morton2D_32_decode(const uint_fast32_t morton, uint_fast16_t& x, uint_fast16_t& y) {
		m2D_d_magicbits_combined(morton, x, y);
	}
	inline void morton2D_64_decode(const uint_fast64_t morton, uint_fast32_t& x, uint_fast32_t& y) {
		m2D_d_sLUT<uint_fast64_t, uint_fast32_t>(morton, x, y);
	}
	inline void morton3D_32_decode(const uint_fast32_t morton, uint_fast16_t& x, uint_fast16_t& y, uint_fast16_t& z) {
		m3D_d_sLUT<uint_fast32_t, uint_fast16_t>(morton, x, y, z);
	}
	inline void morton3D_64_decode(const uint_fast64_t morton, uint_fast32_t& x, uint_fast32_t& y, uint_fast32_t& z) {
		m3D_d_sLUT<uint_fast64_t, uint_fast32_t>(morton, x, y, z);
	}
#endif
}