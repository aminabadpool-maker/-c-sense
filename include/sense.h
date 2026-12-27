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
int sense_pgm_convolve3x3(const sense_pgm_t *src,
                           sense_pgm_t *dst,
                           const int kernel[9],
                           double divisor);
int sense_pgm_sobel_magnitude(const sense_pgm_t *src, sense_pgm_t *dst);
int sense_pgm_threshold(const sense_pgm_t *src, sense_pgm_t *dst, uint8_t thresh);
int sense_pgm_histogram(const sense_pgm_t *img, uint64_t hist[256]);

int sense_wav_parse_header(const uint8_t *hdr, size_t len, sense_wav_info_t *out);
double sense_audio_rms_i16(const int16_t *samples, size_t count);
size_t sense_audio_frame_count(size_t count, size_t frame_len, size_t hop_len);
int sense_audio_frame_energy_i16(const int16_t *samples,
                                   size_t count,
                                   size_t frame_len,
                                   size_t hop_len,
                                   double *energies,
                                   size_t max_frames,
                                   size_t *out_frames);

#endif
