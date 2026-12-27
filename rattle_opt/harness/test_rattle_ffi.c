/* SPDX-License-Identifier: MIT */
#include "ds4_image.h"
#include "ds4_rattle.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double ref_cubic(double x, double a) {
    x = fabs(x);
    if (x < 1.0) return ((a + 2.0) * x - (a + 3.0)) * x * x + 1.0;
    if (x < 2.0) return ((a * x - 5.0 * a) * x + 8.0 * a) * x - 4.0 * a;
    return 0.0;
}

static long double ref_cubic_ld(long double x, long double a) {
    x = fabsl(x);
    if (x < 1.0L) return ((a + 2.0L) * x - (a + 3.0L)) * x * x + 1.0L;
    if (x < 2.0L) return ((a * x - 5.0L * a) * x + 8.0L * a) * x - 4.0L * a;
    return 0.0L;
}

static uint64_t f64_bits(double x) {
    uint64_t u;
    memcpy(&u, &x, sizeof(u));
    return u;
}

typedef struct {
    size_t *t0;
    size_t *t1;
    size_t *off;
    double *w_raw;
    double *w_norm;
    size_t total_taps;
} tap_table;

static tap_table build_taps(size_t src_n, size_t dst_n) {
    tap_table tb = {0};
    double scale = (double)src_n / (double)dst_n;
    double filter = scale >= 1.0 ? 1.0 / scale : 1.0;
    double support = scale >= 1.0 ? 2.0 * scale : 2.0;

    tb.t0 = malloc(dst_n * sizeof(size_t));
    tb.t1 = malloc(dst_n * sizeof(size_t));
    tb.off = malloc(dst_n * sizeof(size_t));
    size_t total = 0;
    for (size_t d = 0; d < dst_n; d++) {
        double center = scale * ((double)d + 0.5);
        int i0 = (int)(center - support + 0.5);
        int i1 = (int)(center + support + 0.5);
        if (i0 < 0) i0 = 0;
        if (i1 > (int)src_n) i1 = (int)src_n;
        tb.t0[d] = (size_t)i0;
        tb.t1[d] = (size_t)i1;
        tb.off[d] = total;
        total += (size_t)(i1 > i0 ? i1 - i0 : 0);
    }
    tb.total_taps = total;
    tb.w_raw = malloc((total > 0 ? total : 1) * sizeof(double));
    tb.w_norm = malloc((total > 0 ? total : 1) * sizeof(double));
    for (size_t d = 0; d < dst_n; d++) {
        double center = scale * ((double)d + 0.5);
        double wsum = 0.0;
        size_t o = tb.off[d];
        size_t n = tb.t1[d] - tb.t0[d];
        for (size_t k = 0; k < n; k++) {
            double w = ds4_rattle_cubic_f64(((double)(tb.t0[d] + k) + 0.5 - center) * filter);
            tb.w_raw[o + k] = w;
            wsum += w;
        }
        double inv = wsum != 0.0 ? 1.0 / wsum : 0.0;
        for (size_t k = 0; k < n; k++) {
            tb.w_norm[o + k] = tb.w_raw[o + k] * inv;
        }
    }
    return tb;
}

static void free_taps(tap_table *tb) {
    free(tb->t0); free(tb->t1); free(tb->off);
    free(tb->w_raw); free(tb->w_norm);
}

static void ref_2d_ld(
        const uint8_t *src, size_t sw, size_t sh,
        float *dst, size_t dw, size_t dh, size_t stride) {
    long double sx = (long double)sw / (long double)dw;
    long double sy = (long double)sh / (long double)dh;
    long double fx = sx >= 1.0L ? 1.0L / sx : 1.0L;
    long double fy = sy >= 1.0L ? 1.0L / sy : 1.0L;
    double sx_d = (double)sw / (double)dw;
    double sy_d = (double)sh / (double)dh;
    double sup_x = sx_d >= 1.0 ? 2.0 * sx_d : 2.0;
    double sup_y = sy_d >= 1.0 ? 2.0 * sy_d : 2.0;

    for (size_t dy = 0; dy < dh; dy++) {
        double cy_d = sy_d * ((double)dy + 0.5);
        int y0 = (int)(cy_d - sup_y + 0.5);
        int y1 = (int)(cy_d + sup_y + 0.5);
        if (y0 < 0) y0 = 0;
        if (y1 > (int)sh) y1 = (int)sh;
        long double cy = sy * ((long double)dy + 0.5L);
        for (size_t dx = 0; dx < dw; dx++) {
            double cx_d = sx_d * ((double)dx + 0.5);
            int x0 = (int)(cx_d - sup_x + 0.5);
            int x1 = (int)(cx_d + sup_x + 0.5);
            if (x0 < 0) x0 = 0;
            if (x1 > (int)sw) x1 = (int)sw;
            long double cx = sx * ((long double)dx + 0.5L);
            long double sum[3] = {0, 0, 0}, wsum = 0;
            for (int iy = y0; iy < y1; iy++) {
                long double wy = ref_cubic_ld(((long double)iy + 0.5L - cy) * fy, -0.5L);
                for (int ix = x0; ix < x1; ix++) {
                    long double wx = ref_cubic_ld(((long double)ix + 0.5L - cx) * fx, -0.5L);
                    long double w = wx * wy;
                    const uint8_t *p = src + ((size_t)iy * sw + (size_t)ix) * 3u;
                    sum[0] += p[0] * w;
                    sum[1] += p[1] * w;
                    sum[2] += p[2] * w;
                    wsum += w;
                }
            }
            float *out = dst + (dy * stride + dx) * 3u;
            for (unsigned c = 0; c < 3; c++) {
                long double v = roundl(sum[c] / wsum);
                if (v < 0.0L) v = 0.0L;
                if (v > 255.0L) v = 255.0L;
                out[c] = (float)v;
            }
        }
    }
}

static double now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

int main(void) {
    /* 1. Cubic kernel 0-ULP check */
    for (int i = -4000; i <= 4000; i++) {
        double x = (double)i * 0.00075;
        double got = ds4_rattle_cubic_f64(x);
        double exp = ref_cubic(x, -0.5);
        if (f64_bits(got) != f64_bits(exp)) {
            fprintf(stderr, "cubic mismatch at x=%.17g: got=%.17g exp=%.17g\n", x, got, exp);
            return 1;
        }
    }
    printf("[PASS] ds4_rattle_cubic_f64: 8001 points 0-ULP bit-exact\n");

    /* 2. AVX2 f64x4 vert_axpy 0-ULP parity across edge lengths */
    static const size_t lens[] = {0, 1, 2, 3, 4, 5, 7, 8, 9, 15, 16, 17, 63, 64, 259};
    for (size_t li = 0; li < sizeof(lens) / sizeof(lens[0]); li++) {
        size_t n = lens[li];
        double *a0 = malloc((n ? n : 1) * sizeof(double));
        double *a1 = malloc((n ? n : 1) * sizeof(double));
        double *h  = malloc((n ? n : 1) * sizeof(double));
        for (size_t i = 0; i < n; i++) {
            a0[i] = a1[i] = sin((double)i * 0.37) * 120.0;
            h[i] = cos((double)i * 0.71) * 255.0;
        }
        ds4_rattle_vert_axpy_base(a0, n, h, n, -0.1875);
        ds4_rattle_vert_axpy_opt(a1, n, h, n, -0.1875);
        for (size_t i = 0; i < n; i++) {
            if (f64_bits(a0[i]) != f64_bits(a1[i])) {
                fprintf(stderr, "vert_axpy mismatch n=%zu i=%zu\n", n, i);
                return 1;
            }
        }
        free(a0); free(a1); free(h);
    }
    printf("[PASS] ds4_rattle_vert_axpy_base vs _opt: 15 lengths 0-ULP bit-exact\n");

    /* 3. Full 2D vs Separable 1D Rattle FFI vs long double reference */
    static const size_t shapes[][5] = {
        {1, 1, 8, 8, 8},
        {1, 17, 13, 5, 16},
        {17, 1, 5, 13, 8},
        {17, 9, 53, 28, 56},
        {64, 48, 128, 96, 128},
        {320, 240, 112, 84, 120},
        {257, 131, 91, 47, 96},
        {640, 480, 160, 120, 168},
    };
    size_t nshapes = sizeof(shapes) / sizeof(shapes[0]);
    for (size_t si = 0; si < nshapes; si++) {
        size_t sw = shapes[si][0], sh = shapes[si][1];
        size_t dw = shapes[si][2], dh = shapes[si][3], stride = shapes[si][4];
        size_t src_len = sh * sw * 3u;
        size_t dst_len = dh * stride * 3u;
        uint8_t *src = malloc(src_len);
        uint32_t rng = (uint32_t)(0x9e3779b9u ^ (si * 2654435761u));
        for (size_t i = 0; i < src_len; i++) {
            rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
            src[i] = (uint8_t)(rng & 255u);
        }
        float *dst_base = calloc(dst_len, sizeof(float));
        float *dst_opt  = calloc(dst_len, sizeof(float));
        float *dst_ld   = calloc(dst_len, sizeof(float));
        double *tmp = malloc(sh * dw * 3u * sizeof(double));
        double *acc = malloc(dw * 3u * sizeof(double));
        tap_table tx = build_taps(sw, dw);
        tap_table ty = build_taps(sh, dh);

        ds4_rattle_bicubic_2d_base(
            src, src_len, sw, sh, dst_base, dst_len, dw, dh, stride,
            tx.t0, dw, tx.t1, dw, tx.off, dw, tx.w_raw, tx.total_taps,
            ty.t0, dh, ty.t1, dh, ty.off, dh, ty.w_raw, ty.total_taps);
        ds4_rattle_bicubic_sep_opt(
            src, src_len, sw, sh, dst_opt, dst_len, dw, dh, stride,
            tx.t0, dw, tx.t1, dw, tx.off, dw, tx.w_norm, tx.total_taps,
            ty.t0, dh, ty.t1, dh, ty.off, dh, ty.w_norm, ty.total_taps,
            tmp, sh * dw * 3u, acc, dw * 3u);
        ref_2d_ld(src, sw, sh, dst_ld, dw, dh, stride);

        float max_diff_bo = 0.0f, max_diff_ol = 0.0f;
        size_t diffs_bo = 0, diffs_ol = 0, diffs_bl = 0;
        for (size_t dy = 0; dy < dh; dy++) {
            for (size_t dx = 0; dx < dw * 3u; dx++) {
                size_t idx = dy * stride * 3u + dx;
                float d_bo = fabsf(dst_base[idx] - dst_opt[idx]);
                float d_ol = fabsf(dst_opt[idx] - dst_ld[idx]);
                float d_bl = fabsf(dst_base[idx] - dst_ld[idx]);
                if (d_bo > max_diff_bo) max_diff_bo = d_bo;
                if (d_ol > max_diff_ol) max_diff_ol = d_ol;
                if (d_bo != 0.0f) diffs_bo++;
                if (d_ol != 0.0f) diffs_ol++;
                if (d_bl != 0.0f) diffs_bl++;
            }
        }
        printf("[PASS] %zux%zu -> %zux%zu (stride %zu): base-vs-opt max=%.1f (diffs=%zu), opt-vs-ld=%zu, base-vs-ld=%zu\n",
               sw, sh, dw, dh, stride, max_diff_bo, diffs_bo, diffs_ol, diffs_bl);
        if (max_diff_bo > 1.0f || max_diff_ol > 1.0f) {
            fprintf(stderr, "FAIL: diff exceeded 1 integer step!\n");
            return 1;
        }

        free_taps(&tx); free_taps(&ty);
        free(src); free(dst_base); free(dst_opt); free(dst_ld); free(tmp); free(acc);
    }

    /* 4. Direct FFI micro-benchmark: 640x480 -> 160x120 */
    {
        size_t sw = 640, sh = 480, dw = 160, dh = 120;
        size_t src_len = sh * sw * 3u, dst_len = dh * dw * 3u;
        uint8_t *src = malloc(src_len);
        memset(src, 137, src_len);
        float *dst = calloc(dst_len, sizeof(float));
        double *tmp = malloc(sh * dw * 3u * sizeof(double));
        double *acc = malloc(dw * 3u * sizeof(double));
        tap_table tx = build_taps(sw, dw);
        tap_table ty = build_taps(sh, dh);
        double tb = 0, to = 0;
        for (int r = 0; r < 5; r++) {
            double t0 = now_sec();
            ds4_rattle_bicubic_2d_base(
                src, src_len, sw, sh, dst, dst_len, dw, dh, dw,
                tx.t0, dw, tx.t1, dw, tx.off, dw, tx.w_raw, tx.total_taps,
                ty.t0, dh, ty.t1, dh, ty.off, dh, ty.w_raw, ty.total_taps);
            double t1 = now_sec();
            ds4_rattle_bicubic_sep_opt(
                src, src_len, sw, sh, dst, dst_len, dw, dh, dw,
                tx.t0, dw, tx.t1, dw, tx.off, dw, tx.w_norm, tx.total_taps,
                ty.t0, dh, ty.t1, dh, ty.off, dh, ty.w_norm, ty.total_taps,
                tmp, sh * dw * 3u, acc, dw * 3u);
            double t2 = now_sec();
            tb += (t1 - t0) * 1e3;
            to += (t2 - t1) * 1e3;
        }
        printf("[BENCH Rattle FFI 640x480->160x120] base=%.3f ms, opt=%.3f ms (%.2fx)\n",
               tb / 5.0, to / 5.0, tb / to);
        free_taps(&tx); free_taps(&ty);
        free(src); free(dst); free(tmp); free(acc);
    }

    return 0;
}
