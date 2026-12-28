#include "sense.h"

#include <math.h>
#include <stdio.h>

static double finite_or_zero(double v) {
    return isfinite(v) ? v : 0.0;
}

int sense_features_write_csv(const char *path, const sense_features_t *feat) {
    if (!path || !feat) {
        return -1;
    }
    FILE *fp = fopen(path, "wb");
    if (!fp) {
        return -1;
    }

    if (fprintf(fp,
                "pgm_mean,edge_mean,edge_on,wav_sample_rate,wav_channels,wav_bits_per_sample,audio_rms,frame_count,vad_active_frames,frame_energies\n") < 0) {
        fclose(fp);
        return -1;
    }

    if (fprintf(fp, "%.6f,%.6f,%llu,%u,%u,%u,%.6f,%zu,%zu,\"",
                finite_or_zero(feat->pgm_mean),
                finite_or_zero(feat->edge_mean),
                (unsigned long long)feat->edge_on,
                feat->wav_sample_rate,
                (unsigned)feat->wav_channels,
                (unsigned)feat->wav_bits_per_sample,
                finite_or_zero(feat->audio_rms),
                feat->frame_count,
                feat->vad_active_frames) < 0) {
        fclose(fp);
        return -1;
    }

    if (feat->frame_energies && feat->frame_count > 0) {
        for (size_t i = 0; i < feat->frame_count; i++) {
            if (i > 0 && fputc(';', fp) == EOF) {
                fclose(fp);
                return -1;
            }
            if (fprintf(fp, "%.6f", finite_or_zero(feat->frame_energies[i])) < 0) {
                fclose(fp);
                return -1;
            }
        }
    }

    if (fprintf(fp, "\"\n") < 0) {
        fclose(fp);
        return -1;
    }

    if (fclose(fp) != 0) {
        return -1;
    }
    return 0;
}

int sense_features_write_json(const char *path, const sense_features_t *feat) {
    if (!path || !feat) {
        return -1;
    }
    FILE *fp = fopen(path, "wb");
    if (!fp) {
        return -1;
    }

    if (fprintf(fp,
                "{\n"
                "  \"vision\": {\n"
                "    \"pgm_mean\": %.6f,\n"
                "    \"edge_mean\": %.6f,\n"
                "    \"edge_on\": %llu\n"
                "  },\n"
                "  \"audio\": {\n"
                "    \"sample_rate\": %u,\n"
                "    \"channels\": %u,\n"
                "    \"bits_per_sample\": %u,\n"
                "    \"rms\": %.6f,\n"
                "    \"frame_count\": %zu,\n"
                "    \"vad_active_frames\": %zu,\n"
                "    \"frame_energies\": [",
                finite_or_zero(feat->pgm_mean),
                finite_or_zero(feat->edge_mean),
                (unsigned long long)feat->edge_on,
                feat->wav_sample_rate,
                (unsigned)feat->wav_channels,
                (unsigned)feat->wav_bits_per_sample,
                finite_or_zero(feat->audio_rms),
                feat->frame_count,
                feat->vad_active_frames) < 0) {
        fclose(fp);
        return -1;
    }

    if (feat->frame_energies && feat->frame_count > 0) {
        for (size_t i = 0; i < feat->frame_count; i++) {
            if (i > 0 && fprintf(fp, ", ") < 0) {
                fclose(fp);
                return -1;
            }
            if (fprintf(fp, "%.6f", finite_or_zero(feat->frame_energies[i])) < 0) {
                fclose(fp);
                return -1;
            }
        }
    }

    if (fprintf(fp, "]\n  }\n}\n") < 0) {
        fclose(fp);
        return -1;
    }

    if (fclose(fp) != 0) {
        return -1;
    }
    return 0;
}
