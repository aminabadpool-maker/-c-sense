#include "sense.h"

#include <stdio.h>
#include <string.h>

int main(void) {
    sense_pgm_t frame = {0};
    if (sense_pgm_alloc(&frame, 8, 8) != 0) {
        fprintf(stderr, "alloc failed\n");
        return 1;
    }
    frame.data[0] = 200;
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

    printf("pgm_mean=%.4f wav_hz=%u rms=%.4f frames=%zu e0=%.6f e1=%.6f e2=%.6f\n",
           mean, wav.sample_rate, rms, n_frames, energies[0], energies[1], energies[2]);
    return 0;
}
