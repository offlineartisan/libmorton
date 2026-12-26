/*------------------------------------------------------------------------------
 * libmorton_rattle.h : C ABI header for proved Rattle libmorton 3D kernels
 *
 * Links against `liblibmorton_rattle.so` built from `rattle_opt/` on x86-64 Linux.
 * Every slice parameter in Rattle (`&[u32]`, `&mut [u32]`, `&[u64]`, `&mut [u64]`)
 * crosses the C ABI as an explicit `(pointer, element_count)` pair.
 *
 * Preconditions (enforced by Rattle `requires` contracts on callers):
 *   - All pointers are non-NULL and valid for at least `*_len` elements.
 *   - Output buffer `out_ptr` does not alias `x_ptr`, `y_ptr`, or `z_ptr`.
 *   - `n <= x_len`, `n <= y_len`, `n <= z_len`, and `n <= out_len`.
 *----------------------------------------------------------------------------*/
#ifndef LIBMORTON_RATTLE_H
#define LIBMORTON_RATTLE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Scalar 30-bit 3D Morton Z-order batch encode (low 10 bits per coordinate).
 * Preconditions: n <= x_len, y_len, z_len, out_len; non-NULL, non-aliasing out.
 */
void libmorton_rattle_morton3d_32_encode_base(
    const uint32_t* x_ptr, size_t x_len,
    const uint32_t* y_ptr, size_t y_len,
    const uint32_t* z_ptr, size_t z_len,
    uint32_t* out_ptr, size_t out_len,
    size_t n);

/**
 * AVX2 8-lane `u32x8` 30-bit 3D Morton Z-order batch encode (proved bit-exact to base).
 * Preconditions: n <= x_len, y_len, z_len, out_len; non-NULL, non-aliasing out.
 */
void libmorton_rattle_morton3d_32_encode_opt(
    const uint32_t* x_ptr, size_t x_len,
    const uint32_t* y_ptr, size_t y_len,
    const uint32_t* z_ptr, size_t z_len,
    uint32_t* out_ptr, size_t out_len,
    size_t n);

/**
 * Scalar 63-bit 3D Morton Z-order batch encode (low 21 bits per coordinate).
 * Preconditions: n <= x_len, y_len, z_len, out_len; non-NULL, non-aliasing out.
 */
void libmorton_rattle_morton3d_64_encode_base(
    const uint64_t* x_ptr, size_t x_len,
    const uint64_t* y_ptr, size_t y_len,
    const uint64_t* z_ptr, size_t z_len,
    uint64_t* out_ptr, size_t out_len,
    size_t n);

/**
 * AVX2 4-lane `u64x4` 63-bit 3D Morton Z-order batch encode (proved bit-exact to base).
 * Preconditions: n <= x_len, y_len, z_len, out_len; non-NULL, non-aliasing out.
 */
void libmorton_rattle_morton3d_64_encode_opt(
    const uint64_t* x_ptr, size_t x_len,
    const uint64_t* y_ptr, size_t y_len,
    const uint64_t* z_ptr, size_t z_len,
    uint64_t* out_ptr, size_t out_len,
    size_t n);

#ifdef __cplusplus
}
#endif

#endif /* LIBMORTON_RATTLE_H */
