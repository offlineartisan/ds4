#include "ds4_image.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static uint64_t fnv1a_bytes(const void *data, size_t n) {
    const uint8_t *p = (const uint8_t *)data;
    uint64_t h = 14695981039346656037ULL;
    for (size_t i = 0; i < n; i++) {
        h ^= (uint64_t)p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static double now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static uint8_t *make_pattern(uint32_t w, uint32_t h) {
    uint8_t *rgb = malloc((size_t)w * h * 3u);
    if (!rgb) abort();
    uint32_t s = 0x12345678u ^ (w * 73856093u) ^ (h * 19349663u);
    for (uint32_t y = 0; y < h; y++) {
        for (uint32_t x = 0; x < w; x++) {
            s ^= s << 13; s ^= s >> 17; s ^= s << 5;
            uint8_t *p = rgb + ((size_t)y * w + x) * 3u;
            p[0] = (uint8_t)((x * 3u + y * 5u + (s & 63u)) & 255u);
            p[1] = (uint8_t)((x * 7u + y * 2u + ((s >> 8) & 63u)) & 255u);
            p[2] = (uint8_t)((x * 11u + y * 13u + ((s >> 16) & 63u)) & 255u);
        }
    }
    return rgb;
}

typedef struct {
    const char *name;
    uint32_t w;
    uint32_t h;
    int mode; /* 0 = ds4, 1 = ds41, 2 = glm53, 3 = qwen4 */
    int rounds;
} case_t;

int main(void) {
    static const case_t cases[] = {
        {"ds4_4k_3840x2160",     3840, 2160, 0, 20},
        {"ds41_1080p_1920x1080", 1920, 1080, 1, 20},
        {"qwen4_2048x1536",      2048, 1536, 3, 20},
        {"glm53_1920x1080",      1920, 1080, 2, 20},
        {"ds4_nonsq_1900x137",   1900,  137, 0, 20},
        {"ds4_upscale_64x48",      64,   48, 0, 20},
        {"ds4_tiny_17x9",          17,    9, 0, 20},
        {"ds4_edge_1x1",            1,    1, 0, 20},
        {"ds4_edge_1x19",           1,   19, 0, 20},
        {"ds4_edge_19x1",          19,    1, 0, 20},
    };
    size_t ncases = sizeof(cases) / sizeof(cases[0]);
    for (size_t i = 0; i < ncases; i++) {
        ds4_image img = {.width = cases[i].w, .height = cases[i].h, .rgb = make_pattern(cases[i].w, cases[i].h)};
        char err[160] = {0};
        uint64_t hash = 0;
        uint32_t cw = 0, ch = 0, pw = 0, ph = 0;
        double times[64];
        int warmup = 2;
        int rounds = cases[i].rounds;
        for (int r = -warmup; r < rounds; r++) {
            double t0 = now_sec();
            if (cases[i].mode == 0 || cases[i].mode == 1) {
                ds4_deepseek4_image_patches p = {0};
                int ok = cases[i].mode == 0
                    ? ds4_image_preprocess_deepseek4(&p, &img, err, sizeof(err))
                    : ds4_image_preprocess_deepseek41(&p, &img, err, sizeof(err));
                if (!ok) { fprintf(stderr, "FAIL %s: %s\n", cases[i].name, err); return 1; }
                double t1 = now_sec();
                if (r >= 0) times[r] = (t1 - t0) * 1e3;
                if (r == 0) {
                    cw = p.content_width; ch = p.content_height;
                    pw = p.padded_width; ph = p.padded_height;
                    hash = fnv1a_bytes(p.patches, (size_t)p.patch_count * 3u * 14u * 14u * sizeof(float));
                }
                ds4_deepseek4_image_patches_free(&p);
            } else {
                ds4_image_patches p = {0};
                int ok = cases[i].mode == 2
                    ? ds4_image_preprocess_glm53(&p, &img, 64, 1024, err, sizeof(err))
                    : ds4_image_preprocess_qwen4(&p, &img, 64, 1024, err, sizeof(err));
                if (!ok) { fprintf(stderr, "FAIL %s: %s\n", cases[i].name, err); return 1; }
                double t1 = now_sec();
                if (r >= 0) times[r] = (t1 - t0) * 1e3;
                if (r == 0) {
                    cw = p.content_width; ch = p.content_height;
                    pw = p.padded_width; ph = p.padded_height;
                    size_t vals = cases[i].mode == 2
                        ? (size_t)p.patch_count * 3u * 2u * 14u * 14u
                        : (size_t)p.patch_count * 3u * 16u * 16u;
                    hash = fnv1a_bytes(p.patches, vals * sizeof(float));
                }
                ds4_image_patches_free(&p);
            }
        }
        /* sort times for median */
        for (int a = 0; a < rounds; a++) {
            for (int b = a + 1; b < rounds; b++) {
                if (times[b] < times[a]) { double t = times[a]; times[a] = times[b]; times[b] = t; }
            }
        }
        printf("%-22s %4ux%-4u -> content %4ux%-4u (pad %4ux%-4u) median=%8.3f ms  min=%8.3f ms  fnv64=%016llx\n",
               cases[i].name, cases[i].w, cases[i].h, cw, ch, pw, ph,
               times[rounds / 2], times[0], (unsigned long long)hash);
        free(img.rgb);
    }
    return 0;
}
