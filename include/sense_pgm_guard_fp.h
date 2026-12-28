#ifndef SENSE_PGM_GUARD_FP_H
#define SENSE_PGM_GUARD_FP_H

#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define SENSE_PGM_MAX_DIM 65536u

static inline int sense_pgm_check_file_dims(FILE *fp, int width, int height) {
    if (width <= 0 || height <= 0) return -1;
    unsigned w = (unsigned)width;
    unsigned h = (unsigned)height;
    if (w > SENSE_PGM_MAX_DIM || h > SENSE_PGM_MAX_DIM) return -1;

    size_t sw = (size_t)w;
    size_t sh = (size_t)h;
    if (sw > SIZE_MAX / sh) return -1;
    size_t need = sw * sh;

    if (!fp) return 0;
    long cur = ftell(fp);
    if (cur < 0) return 0;
    if (fseek(fp, 0, SEEK_END) != 0) return 0;
    long end_pos = ftell(fp);
    if (end_pos < 0 || fseek(fp, cur, SEEK_SET) != 0) return 0;
    if (end_pos < cur) return -1;
    if ((size_t)(end_pos - cur) < need) return -1;
    return 0;
}

#endif
