#include "sense.h"

#include <math.h>
#include <string.h>

static uint16_t read_u16_le(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t read_u32_le(const uint8_t *p) {
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

int sense_wav_parse_header(const uint8_t *hdr, size_t len, sense_wav_info_t *out) {
    if (!hdr || !out || len < 44) {
        return -1;
    }
    if (memcmp(hdr, "RIFF", 4) != 0 || memcmp(hdr + 8, "WAVE", 4) != 0) {
        return -1;
    }
    if (memcmp(hdr + 12, "fmt ", 4) != 0 || memcmp(hdr + 36, "data", 4) != 0) {
        return -1;
    }
    uint16_t audio_format = read_u16_le(hdr + 20);
    if (audio_format != 1) {
        return -1;
    }
    out->channels = read_u16_le(hdr + 22);
    out->sample_rate = read_u32_le(hdr + 24);
    out->bits_per_sample = read_u16_le(hdr + 34);
    out->data_bytes = read_u32_le(hdr + 40);
    if (out->channels == 0 || out->sample_rate == 0 || out->bits_per_sample == 0) {
        return -1;
    }
    return 0;
}

double sense_audio_rms_i16(const int16_t *samples, size_t count) {
    if (!samples || count == 0) {
        return 0.0;
    }
    double acc = 0.0;
    for (size_t i = 0; i < count; i++) {
        double s = (double)samples[i] / 32768.0;
        acc += s * s;
    }
    return sqrt(acc / (double)count);
}
