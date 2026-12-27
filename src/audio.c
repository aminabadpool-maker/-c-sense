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

size_t sense_audio_frame_count(size_t count, size_t frame_len, size_t hop_len) {
    if (count == 0 || frame_len == 0 || hop_len == 0 || count < frame_len) {
        return 0;
    }
    return 1 + (count - frame_len) / hop_len;
}

int sense_audio_frame_energy_i16(const int16_t *samples,
                                   size_t count,
                                   size_t frame_len,
                                   size_t hop_len,
                                   double *energies,
                                   size_t max_frames,
                                   size_t *out_frames) {
    if (!samples || !energies || !out_frames) {
        return -1;
    }
    size_t frames = sense_audio_frame_count(count, frame_len, hop_len);
    if (frames == 0 || frames > max_frames) {
        return -1;
    }
    for (size_t f = 0; f < frames; f++) {
        size_t start = f * hop_len;
        double acc = 0.0;
        for (size_t i = 0; i < frame_len; i++) {
            double s = (double)samples[start + i] / 32768.0;
            acc += s * s;
        }
        energies[f] = acc / (double)frame_len;
    }
    *out_frames = frames;
    return 0;
}

int sense_audio_vad_energy(const double *energies,
                           size_t frame_count,
                           double threshold,
                           uint8_t *vad_mask,
                           size_t *out_active_frames) {
    if (!energies || !vad_mask || !out_active_frames || frame_count == 0) {
        return -1;
    }
    size_t active = 0;
    for (size_t i = 0; i < frame_count; i++) {
        uint8_t is_active = (energies[i] >= threshold) ? 1u : 0u;
        vad_mask[i] = is_active;
        if (is_active) {
            active++;
        }
    }
    *out_active_frames = active;
    return 0;
}
