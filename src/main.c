#include "sense.h"

#include <stdio.h>
#include <string.h>

int main(void) {
    sense_pgm_t frame = {0};
    if (sense_pgm_alloc(&frame, 8, 8) != 0) {
        fprintf(stderr, "alloc failed\n");
        return 1;
    }
    for (int y = 0; y < frame.height; y++) {
        for (int x = 4; x < frame.width; x++) {
            frame.data[(size_t)y * (size_t)frame.width + (size_t)x] = 220;
        }
    }
    if (sense_pgm_write_p5("test_frame.pgm", &frame) != 0) {
        sense_pgm_free(&frame);
        fprintf(stderr, "pgm write failed\n");
        return 1;
    }
    sense_pgm_free(&frame);

    sense_pgm_t loaded = {0};
    if (sense_pgm_read_p5("test_frame.pgm", &loaded) != 0) {
        fprintf(stderr, "pgm read failed\n");
        return 1;
    }
    double mean = sense_pgm_mean(&loaded);

    uint64_t hist[256] = {0};
    if (sense_pgm_histogram(&loaded, hist) != 0) {
        sense_pgm_free(&loaded);
        fprintf(stderr, "histogram failed\n");
        return 1;
    }

    static const int box3x3[9] = {
        1, 1, 1,
        1, 1, 1,
        1, 1, 1
    };
    sense_pgm_t blurred = {0};
    if (sense_pgm_convolve3x3(&loaded, &blurred, box3x3, 9.0) != 0) {
        sense_pgm_free(&loaded);
        fprintf(stderr, "convolve failed\n");
        return 1;
    }

    sense_pgm_t edges = {0};
    if (sense_pgm_sobel_magnitude(&loaded, &edges) != 0) {
        sense_pgm_free(&blurred);
        sense_pgm_free(&loaded);
        fprintf(stderr, "sobel failed\n");
        return 1;
    }
    double edge_mean = sense_pgm_mean(&edges);

    sense_pgm_t edge_mask = {0};
    if (sense_pgm_threshold(&edges, &edge_mask, 128) != 0) {
        sense_pgm_free(&edges);
        sense_pgm_free(&blurred);
        sense_pgm_free(&loaded);
        fprintf(stderr, "threshold failed\n");
        return 1;
    }

    uint64_t edge_on = 0;
    size_t total_px = (size_t)edge_mask.width * (size_t)edge_mask.height;
    for (size_t i = 0; i < total_px; i++) {
        if (edge_mask.data[i] == 255u) {
            edge_on++;
        }
    }

    sense_pgm_free(&edge_mask);
    sense_pgm_free(&edges);
    sense_pgm_free(&blurred);
    sense_pgm_free(&loaded);

    uint8_t wav_hdr[44] = {0};
    memcpy(wav_hdr + 0, "RIFF", 4);
    wav_hdr[4] = 36;
    memcpy(wav_hdr + 8, "WAVEfmt ", 8);
    wav_hdr[16] = 16;
    wav_hdr[20] = 1;
    wav_hdr[22] = 1;
    wav_hdr[24] = 0x80;
    wav_hdr[25] = 0x3e;
    wav_hdr[34] = 16;
    memcpy(wav_hdr + 36, "data", 4);
    wav_hdr[40] = 16;

    sense_wav_info_t wav = {0};
    if (sense_wav_parse_header(wav_hdr, sizeof(wav_hdr), &wav) != 0) {
        fprintf(stderr, "wav parse failed\n");
        return 1;
    }

    int16_t pcm[8] = {1000, -1000, 2000, -2000, 4000, -4000, 500, -500};
    double rms = sense_audio_rms_i16(pcm, 8);

    double energies[4] = {0};
    size_t n_frames = 0;
    if (sense_audio_frame_energy_i16(pcm, 8, 4, 2, energies, 4, &n_frames) != 0) {
        fprintf(stderr, "framing failed\n");
        return 1;
    }

    uint8_t vad_mask[4] = {0};
    size_t vad_active = 0;
    if (sense_audio_vad_energy(energies, n_frames, 0.005, vad_mask, &vad_active) != 0) {
        fprintf(stderr, "vad failed\n");
        return 1;
    }

    sense_features_t feat = {
        .pgm_mean = mean,
        .edge_mean = edge_mean,
        .edge_on = edge_on,
        .wav_sample_rate = wav.sample_rate,
        .wav_channels = wav.channels,
        .wav_bits_per_sample = wav.bits_per_sample,
        .audio_rms = rms,
        .frame_count = n_frames,
        .vad_active_frames = vad_active,
        .frame_energies = energies
    };

    if (sense_features_write_csv("sense_features.csv", &feat) != 0 ||
        sense_features_write_json("sense_features.json", &feat) != 0) {
        fprintf(stderr, "export failed\n");
        return 1;
    }

    printf("pgm_mean=%.4f edge_mean=%.4f edge_on=%llu wav_hz=%u rms=%.4f frames=%zu vad_active=%zu\n",
           mean, edge_mean,
           (unsigned long long)edge_on,
           wav.sample_rate, rms, n_frames, vad_active);
    return 0;
}
