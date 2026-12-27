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

typedef struct {
    double pgm_mean;
    double edge_mean;
    uint64_t edge_on;
    uint32_t wav_sample_rate;
    uint16_t wav_channels;
    uint16_t wav_bits_per_sample;
    double audio_rms;
    size_t frame_count;
    size_t vad_active_frames;
    const double *frame_energies;
} sense_features_t;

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
int sense_audio_vad_energy(const double *energies,
                           size_t frame_count,
                           double threshold,
                           uint8_t *vad_mask,
                           size_t *out_active_frames);

int sense_features_write_csv(const char *path, const sense_features_t *feat);
int sense_features_write_json(const char *path, const sense_features_t *feat);

#endif
