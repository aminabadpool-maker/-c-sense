#ifndef SENSE_H
#define SENSE_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    int width;
    int height;
    uint8_t *data;
} sense_pgm_t;

typedef struct {
    uint32_t sample_rate;
    uint16_t channels;
    uint16_t bits_per_sample;
    uint32_t data_bytes;
} sense_wav_info_t;

int sense_pgm_alloc(sense_pgm_t *img, int width, int height);
void sense_pgm_free(sense_pgm_t *img);
double sense_pgm_mean(const sense_pgm_t *img);
int sense_pgm_write_p5(const char *path, const sense_pgm_t *img);
int sense_pgm_read_p5(const char *path, sense_pgm_t *img);

int sense_wav_parse_header(const uint8_t *hdr, size_t len, sense_wav_info_t *out);
double sense_audio_rms_i16(const int16_t *samples, size_t count);

#endif
