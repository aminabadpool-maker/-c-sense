#include "sense.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int sense_pgm_alloc(sense_pgm_t *img, int width, int height) {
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

int sense_pgm_read_p5(const char *path, sense_pgm_t *img) {
    if (!path || !img) {
        return -1;
    }
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        return -1;
    }
    char magic[4] = {0};
    int w = 0;
    int h = 0;
    int maxval = 0;
    if (fscanf(fp, "%3s %d %d %d", magic, &w, &h, &maxval) != 4) {
        fclose(fp);
        return -1;
    }
    if (strcmp(magic, "P5") != 0 || maxval <= 0 || maxval > 255) {
        fclose(fp);
        return -1;
    }
    int ch = fgetc(fp);
    if (ch == EOF) {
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
