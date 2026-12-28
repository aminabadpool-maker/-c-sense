#include "sense.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../include/sense_pgm_guard_fp.h"

static int clamp_int(int v, int lo, int hi) {
    if (v < lo) {
        return lo;
    }
    if (v > hi) {
        return hi;
    }
    return v;
}

static uint8_t clamp_u8_double(double v) {
    if (v <= 0.0) {
        return 0;
    }
    if (v >= 255.0) {
        return 255;
    }
    return (uint8_t)(v + 0.5);
}

int sense_pgm_alloc(sense_pgm_t *img, int width, int height) {
    if (width <= 0 || height <= 0 || width > (int)SENSE_PGM_MAX_DIM || height > (int)SENSE_PGM_MAX_DIM) return -1;
    if (!img || width <= 0 || height <= 0) {
        return -1;
    }
    if ((size_t)width > SIZE_MAX / (size_t)height) {
        return -1;
    }
    size_t total = (size_t)width * (size_t)height;
    img->data = (uint8_t *)calloc(total, 1);
    if (!img->data) {
        img->width = 0;
        img->height = 0;
        return -1;
    }
    img->width = width;
    img->height = height;
    return 0;
}

void sense_pgm_free(sense_pgm_t *img) {
    if (!img) {
        return;
    }
    free(img->data);
    img->data = NULL;
    img->width = 0;
    img->height = 0;
}

double sense_pgm_mean(const sense_pgm_t *img) {
    if (!img || !img->data || img->width <= 0 || img->height <= 0) {
        return 0.0;
    }
    size_t total = (size_t)img->width * (size_t)img->height;
    uint64_t sum = 0;
    for (size_t i = 0; i < total; i++) {
        sum += img->data[i];
    }
    return (double)sum / (double)total;
}

int sense_pgm_write_p5(const char *path, const sense_pgm_t *img) {
    if (!path || !img || !img->data || img->width <= 0 || img->height <= 0) {
        return -1;
    }
    FILE *fp = fopen(path, "wb");
    if (!fp) {
        return -1;
    }
    if (fprintf(fp, "P5\n%d %d\n255\n", img->width, img->height) < 0) {
        fclose(fp);
        return -1;
    }
    size_t total = (size_t)img->width * (size_t)img->height;
    if (fwrite(img->data, 1, total, fp) != total) {
        fclose(fp);
        return -1;
    }
    if (fclose(fp) != 0) {
        return -1;
    }
    return 0;
}

static int read_pgm_token(FILE *fp, char *buf, size_t cap) {
    size_t n = 0;
    int c;
    for (;;) {
        c = fgetc(fp);
        if (c == EOF) return -1;
        if (c == '#') {
            while ((c = fgetc(fp)) != EOF && c != '\n') {}
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
        break;
    }
    while (c != EOF && c != '#' && c != ' ' && c != '\t' && c != '\r' && c != '\n') {
        if (n + 1 >= cap) return -1;
        buf[n++] = (char)c;
        c = fgetc(fp);
    }
    if (c == '#') {
        while ((c = fgetc(fp)) != EOF && c != '\n') {}
    }
    buf[n] = '\0';
    return (n > 0) ? 0 : -1;
}

int sense_pgm_read_p5(const char *path, sense_pgm_t *img) {
    if (!path || !img) {
        return -1;
    }
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        return -1;
    }
    char tok[32];
    if (read_pgm_token(fp, tok, sizeof(tok)) != 0 || strcmp(tok, "P5") != 0) {
        fclose(fp);
        return -1;
    }
    char *end = NULL;
    long w_l = 0, h_l = 0, mv_l = 0;
    if (read_pgm_token(fp, tok, sizeof(tok)) != 0) { fclose(fp); return -1; }
    w_l = strtol(tok, &end, 10);
    if (*tok == '\0' || *end != '\0' || w_l <= 0 || w_l > INT32_MAX) { fclose(fp); return -1; }
    if (read_pgm_token(fp, tok, sizeof(tok)) != 0) { fclose(fp); return -1; }
    h_l = strtol(tok, &end, 10);
    if (*tok == '\0' || *end != '\0' || h_l <= 0 || h_l > INT32_MAX) { fclose(fp); return -1; }
    if (read_pgm_token(fp, tok, sizeof(tok)) != 0) { fclose(fp); return -1; }
    mv_l = strtol(tok, &end, 10);
    if (*tok == '\0' || *end != '\0' || mv_l <= 0 || mv_l > 255) { fclose(fp); return -1; }
    int w = (int)w_l;
    int h = (int)h_l;
    if (sense_pgm_check_file_dims(fp, w, h) != 0) {
        fclose(fp);
        return -1;
    }
    sense_pgm_t tmp = {0};
    if (sense_pgm_alloc(&tmp, w, h) != 0) {
        fclose(fp);
        return -1;
    }
    size_t total = (size_t)w * (size_t)h;
    if (fread(tmp.data, 1, total, fp) != total) {
        sense_pgm_free(&tmp);
        fclose(fp);
        return -1;
    }
    fclose(fp);
    sense_pgm_free(img);
    *img = tmp;
    return 0;
}

int sense_pgm_convolve3x3(const sense_pgm_t *src,
                           sense_pgm_t *dst,
                           const int kernel[9],
                           double divisor) {
    if (!src || !dst || !kernel || !src->data || src->width <= 0 || src->height <= 0) {
        return -1;
    }
    if (src == dst) {
        return -1;
    }
    double div = (fabs(divisor) < 1e-12) ? 1.0 : divisor;

    sense_pgm_t tmp = {0};
    if (sense_pgm_alloc(&tmp, src->width, src->height) != 0) {
        return -1;
    }

    int w = src->width;
    int h = src->height;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            int64_t acc = 0;
            for (int ky = -1; ky <= 1; ky++) {
                int sy = clamp_int(y + ky, 0, h - 1);
                for (int kx = -1; kx <= 1; kx++) {
                    int sx = clamp_int(x + kx, 0, w - 1);
                    int k = kernel[(ky + 1) * 3 + (kx + 1)];
                    acc += (int64_t)src->data[(size_t)sy * (size_t)w + (size_t)sx] * (int64_t)k;
                }
            }
            tmp.data[(size_t)y * (size_t)w + (size_t)x] = clamp_u8_double((double)acc / div);
        }
    }

    sense_pgm_free(dst);
    *dst = tmp;
    return 0;
}

int sense_pgm_sobel_magnitude(const sense_pgm_t *src, sense_pgm_t *dst) {
    if (!src || !dst || !src->data || src->width <= 0 || src->height <= 0) {
        return -1;
    }
    if (src == dst) {
        return -1;
    }

    static const int kx[9] = {
        -1, 0, 1,
        -2, 0, 2,
        -1, 0, 1
    };
    static const int ky[9] = {
        -1, -2, -1,
         0,  0,  0,
         1,  2,  1
    };

    sense_pgm_t tmp = {0};
    if (sense_pgm_alloc(&tmp, src->width, src->height) != 0) {
        return -1;
    }

    int w = src->width;
    int h = src->height;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            int64_t gx = 0;
            int64_t gy = 0;
            for (int j = -1; j <= 1; j++) {
                int sy = clamp_int(y + j, 0, h - 1);
                for (int i = -1; i <= 1; i++) {
                    int sx = clamp_int(x + i, 0, w - 1);
                    int64_t p = (int64_t)src->data[(size_t)sy * (size_t)w + (size_t)sx];
                    size_t idx = (size_t)((j + 1) * 3 + (i + 1));
                    gx += p * (int64_t)kx[idx];
                    gy += p * (int64_t)ky[idx];
                }
            }
            double mag = hypot((double)gx, (double)gy);
            tmp.data[(size_t)y * (size_t)w + (size_t)x] = clamp_u8_double(mag);
        }
    }

    sense_pgm_free(dst);
    *dst = tmp;
    return 0;
}

int sense_pgm_threshold(const sense_pgm_t *src, sense_pgm_t *dst, uint8_t thresh) {
    if (!src || !dst || !src->data || src->width <= 0 || src->height <= 0) {
        return -1;
    }
    if (src == dst) {
        return -1;
    }

    sense_pgm_t tmp = {0};
    if (sense_pgm_alloc(&tmp, src->width, src->height) != 0) {
        return -1;
    }

    size_t total = (size_t)src->width * (size_t)src->height;
    for (size_t i = 0; i < total; i++) {
        tmp.data[i] = (src->data[i] >= thresh) ? 255u : 0u;
    }

    sense_pgm_free(dst);
    *dst = tmp;
    return 0;
}

int sense_pgm_histogram(const sense_pgm_t *img, uint64_t hist[256]) {
    if (!img || !hist || !img->data || img->width <= 0 || img->height <= 0) {
        return -1;
    }

    memset(hist, 0, sizeof(uint64_t) * 256u);
    size_t total = (size_t)img->width * (size_t)img->height;
    for (size_t i = 0; i < total; i++) {
        hist[img->data[i]]++;
    }
    return 0;
}
