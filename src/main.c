#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include "sense.h"

#include <errno.h>
#include <stdio.h>
#include <limits.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <stdlib.h>
#include <string.h>

#include <math.h>
typedef struct {
    const char *pgm_path;
    const char *wav_path;
    const char *csv_path;
    const char *json_path;
    uint8_t edge_thresh;
    double vad_thresh;
    size_t frame_len;
    size_t hop_len;
} cli_opts_t;

static void print_usage(const char *prog) {
    fprintf(stderr,
            "Usage: %s [--pgm file.pgm] [--wav file.wav] [--csv out.csv] [--json out.json]\n"
            "          [--thresh 0..255] [--vad-thresh double] [--frame-len N] [--hop-len N]\n",
            prog);
}

static int parse_size_arg(const char *s, size_t *out) {
    if (!s || !*s || !out || s[0] == '-' || strchr(s, '-') != NULL) {
        return -1;
    }
    if (!s || !*s || !out) {
        return -1;
    }
    errno = 0;
    char *end = NULL;
    unsigned long long v = strtoull(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0' || v == 0) {
        return -1;
    }
    *out = (size_t)v;
    return 0;
}

static int parse_cli(int argc, char **argv, cli_opts_t *opts) {
    opts->pgm_path = NULL;
    opts->wav_path = NULL;
    opts->csv_path = "sense_features.csv";
    opts->json_path = "sense_features.json";
    opts->edge_thresh = 128;
    opts->vad_thresh = 0.005;
    opts->frame_len = 4;
    opts->hop_len = 2;

    for (int i = 1; i < argc; i++) {
        const char *arg = argv[i];
        if (strcmp(arg, "--help") == 0 || strcmp(arg, "-h") == 0) {
            print_usage(argv[0]);
            return 1;
        } else if (strcmp(arg, "--pgm") == 0 && i + 1 < argc) {
            opts->pgm_path = argv[++i];
        } else if (strcmp(arg, "--wav") == 0 && i + 1 < argc) {
            opts->wav_path = argv[++i];
        } else if (strcmp(arg, "--csv") == 0 && i + 1 < argc) {
            opts->csv_path = argv[++i];
        } else if (strcmp(arg, "--json") == 0 && i + 1 < argc) {
            opts->json_path = argv[++i];
        } else if (strcmp(arg, "--thresh") == 0 && i + 1 < argc) {
            const char *val_s = argv[++i];
            if (!val_s || !*val_s || strchr(val_s, '-') != NULL) {
                fprintf(stderr, "error: invalid --thresh value\n");
                return -1;
            }
            errno = 0;
            char *end = NULL;
            unsigned long v = strtoul(val_s, &end, 10);
            if (errno != 0 || end == val_s || *end != '\0' || v == 0ul || v > 255ul) {
                fprintf(stderr, "error: invalid --thresh value\n");
                return -1;
            }
            opts->edge_thresh = (uint8_t)v;
        } else if (strcmp(arg, "--vad-thresh") == 0 && i + 1 < argc) {
            errno = 0;
            char *end = NULL;
            double v = strtod(argv[++i], &end);
            if (errno != 0 || end == argv[i] || *end != '\0') {
                return -1;
            }
            opts->vad_thresh = v;
        } else if (strcmp(arg, "--frame-len") == 0 && i + 1 < argc) {
            if (parse_size_arg(argv[++i], &opts->frame_len) != 0) {
                return -1;
            }
        } else if (strcmp(arg, "--hop-len") == 0 && i + 1 < argc) {
            if (parse_size_arg(argv[++i], &opts->hop_len) != 0) {
                return -1;
            }
        } else {
            return -1;
        }
    }
    if (opts->hop_len == 0) {
        fprintf(stderr, "error: invalid --hop-len value\n");
        return -1;
    }
    if (!isfinite(opts->vad_thresh) || opts->vad_thresh < 0.0) {
        fprintf(stderr, "error: invalid --vad-thresh value\n");
        return -1;
    }
    return 0;
}

static int load_wav_pcm16_mono(const char *path,
                               sense_wav_info_t *info,
                               int16_t **out_samples,
                               size_t *out_count) {
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        return -1;
    }
    uint8_t hdr[44];
    if (fread(hdr, 1, sizeof(hdr), fp) != sizeof(hdr)) {
        fclose(fp);
        return -1;
    }
    if (sense_wav_parse_header(hdr, sizeof(hdr), info) != 0) {
        fclose(fp);
        return -1;
    }
    if (info->bits_per_sample != 16 || info->channels != 1) {
        fclose(fp);
        return -1;
    }

    size_t sample_count = (size_t)info->data_bytes / sizeof(int16_t);
    if (sample_count == 0) {
        fclose(fp);
        return -1;
    }
    /* SENSE_WAV_SIZE_GUARD */
    struct stat st_wav;
    if (fstat(fileno(fp), &st_wav) != 0 || st_wav.st_size <= (off_t)sizeof(hdr)) {
        fclose(fp);
        return -1;
    }
    size_t avail_bytes = (size_t)((uint64_t)st_wav.st_size - sizeof(hdr));
    size_t avail_samples = avail_bytes / sizeof(int16_t);
    if (sample_count == 0 || avail_samples == 0) {
        fclose(fp);
        return -1;
    }
    if (sample_count > avail_samples) {
        sample_count = avail_samples;
    }
    if (sample_count > (SIZE_MAX / sizeof(int16_t))) {
        fclose(fp);
        return -1;
    }
    int16_t *samples = (int16_t *)malloc(sample_count * sizeof(int16_t));
    if (!samples) {
        fclose(fp);
        return -1;
    }
    if (!samples) {
        fclose(fp);
        return -1;
    }
    size_t read_n = fread(samples, sizeof(int16_t), sample_count, fp);
    fclose(fp);
    if (read_n != sample_count) {
        free(samples);
        return -1;
    }
    *out_samples = samples;
    *out_count = sample_count;
    return 0;
}

int main(int argc, char **argv) {
    int sense_exit_code = 0;
    cli_opts_t opts;
    int rc = parse_cli(argc, argv, &opts);
    if (rc != 0) {
        if (rc < 0) {
            print_usage(argv[0]);
            return 1;
        }
        return 0;
    }

    sense_pgm_t loaded = {0};
    const char *temp_pgm = NULL;
    if (opts.pgm_path) {
        if (sense_pgm_read_p5(opts.pgm_path, &loaded) != 0) {
            fprintf(stderr, "pgm read failed: %s\n", opts.pgm_path);
            sense_exit_code = 1;
            return 1;
        }
    } else {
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
        temp_pgm = "test_frame.pgm";
        if (sense_pgm_write_p5(temp_pgm, &frame) != 0) {
            sense_pgm_free(&frame);
            fprintf(stderr, "pgm write failed\n");
            return 1;
        }
        sense_pgm_free(&frame);
        if (sense_pgm_read_p5(temp_pgm, &loaded) != 0) {
            fprintf(stderr, "pgm read failed\n");
            return 1;
        }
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
    if (sense_pgm_threshold(&edges, &edge_mask, opts.edge_thresh) != 0) {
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

    sense_wav_info_t wav = {0};
    int16_t *pcm_heap = NULL;
    const int16_t *pcm = NULL;
    size_t pcm_count = 0;

    if (opts.wav_path) {
        if (load_wav_pcm16_mono(opts.wav_path, &wav, &pcm_heap, &pcm_count) != 0) {
            fprintf(stderr, "wav load failed: %s\n", opts.wav_path);
            sense_exit_code = 1;
            return 1;
        }
        pcm = pcm_heap;
    } else {
        static const int16_t demo_pcm[8] = {1000, -1000, 2000, -2000, 4000, -4000, 500, -500};
        wav.sample_rate = 16000;
        wav.channels = 1;
        wav.bits_per_sample = 16;
        wav.data_bytes = sizeof(demo_pcm);
        pcm = demo_pcm;
        pcm_count = 8;
    }

    double rms = sense_audio_rms_i16(pcm, pcm_count);
    size_t n_frames = sense_audio_frame_count(pcm_count, opts.frame_len, opts.hop_len);
    double *energies = NULL;
    uint8_t *vad_mask = NULL;
    size_t vad_active = 0;

    if (n_frames > 0) {
        energies = (double *)calloc(n_frames, sizeof(double));
        vad_mask = (uint8_t *)calloc(n_frames, sizeof(uint8_t));
        if (!energies || !vad_mask) {
            free(energies);
            free(vad_mask);
            free(pcm_heap);
            fprintf(stderr, "frame alloc failed\n");
            return 1;
        }
        size_t out_frames = 0;
        if (sense_audio_frame_energy_i16(pcm, pcm_count, opts.frame_len, opts.hop_len,
                                         energies, n_frames, &out_frames) != 0) {
            free(energies);
            free(vad_mask);
            free(pcm_heap);
            fprintf(stderr, "framing failed\n");
            return 1;
        }
        if (!isfinite(opts.vad_thresh) || opts.vad_thresh < 0.0) {
            fprintf(stderr, "error: invalid --vad-thresh value\n");
            return 1;
        }
        if (sense_audio_vad_energy(energies, out_frames, opts.vad_thresh,
                                   vad_mask, &vad_active) != 0) {
            free(energies);
            free(vad_mask);
            free(pcm_heap);
            fprintf(stderr, "vad failed\n");
            return 1;
        }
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

    if (sense_features_write_csv(opts.csv_path, &feat) != 0 ||
        sense_features_write_json(opts.json_path, &feat) != 0) {
        free(energies);
        free(vad_mask);
        free(pcm_heap);
        fprintf(stderr, "export failed\n");
        return 1;
    }

    printf("pgm_mean=%.4f edge_mean=%.4f edge_on=%llu wav_hz=%u rms=%.4f frames=%zu vad_active=%zu\n",
           mean, edge_mean,
           (unsigned long long)edge_on,
           wav.sample_rate, rms, n_frames, vad_active);

    free(energies);
    free(vad_mask);
    free(pcm_heap);
    if (temp_pgm) {
        remove(temp_pgm);
    }
    return sense_exit_code;
}
