/* SPDX-License-Identifier: MIT */
#ifndef DS4_RATTLE_H
#define DS4_RATTLE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Exact binary64 Catmull-Rom (a = -0.5) cubic kernel. */
double ds4_rattle_cubic_f64(double x);

/* Preconditions: acc_ptr != NULL, hrow_ptr != NULL, non-aliasing, acc_len == hrow_len. */
void ds4_rattle_vert_axpy_base(
        double *acc_ptr, size_t acc_len,
        const double *hrow_ptr, size_t hrow_len,
        double wy);

/* Preconditions: acc_ptr != NULL, hrow_ptr != NULL, non-aliasing, acc_len == hrow_len. */
void ds4_rattle_vert_axpy_opt(
        double *acc_ptr, size_t acc_len,
        const double *hrow_ptr, size_t hrow_len,
        double wy);

/* Preconditions:
 *   1 <= src_w, src_h, dst_w, dst_h <= 16384; dst_w <= dst_stride <= 16384;
 *   src_len >= src_h * src_w * 3; dst_len >= dst_h * dst_stride * 3;
 *   tap spans satisfy x0 <= x1 <= src_w, wx_off + (x1 - x0) <= wxs_len,
 *   and y0 <= y1 <= src_h, wy_off + (y1 - y0) <= wys_len; non-aliasing. */
void ds4_rattle_bicubic_2d_base(
        const uint8_t *src_ptr, size_t src_len,
        size_t src_w, size_t src_h,
        float *dst_ptr, size_t dst_len,
        size_t dst_w, size_t dst_h, size_t dst_stride,
        const size_t *x0s_ptr, size_t x0s_len,
        const size_t *x1s_ptr, size_t x1s_len,
        const size_t *wx_offs_ptr, size_t wx_offs_len,
        const double *wxs_ptr, size_t wxs_len,
        const size_t *y0s_ptr, size_t y0s_len,
        const size_t *y1s_ptr, size_t y1s_len,
        const size_t *wy_offs_ptr, size_t wy_offs_len,
        const double *wys_ptr, size_t wys_len);

/* Preconditions: same as ds4_rattle_bicubic_2d_base, plus
 *   tmp_len >= src_h * dst_w * 3 and acc_len == dst_w * 3; non-aliasing. */
void ds4_rattle_bicubic_sep_opt(
        const uint8_t *src_ptr, size_t src_len,
        size_t src_w, size_t src_h,
        float *dst_ptr, size_t dst_len,
        size_t dst_w, size_t dst_h, size_t dst_stride,
        const size_t *x0s_ptr, size_t x0s_len,
        const size_t *x1s_ptr, size_t x1s_len,
        const size_t *wx_offs_ptr, size_t wx_offs_len,
        const double *wx_norm_ptr, size_t wx_norm_len,
        const size_t *y0s_ptr, size_t y0s_len,
        const size_t *y1s_ptr, size_t y1s_len,
        const size_t *wy_offs_ptr, size_t wy_offs_len,
        const double *wy_norm_ptr, size_t wy_norm_len,
        double *tmp_ptr, size_t tmp_len,
        double *acc_ptr, size_t acc_len);

#ifdef __cplusplus
}
#endif

#endif
