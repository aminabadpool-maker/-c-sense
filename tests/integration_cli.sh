#!/usr/bin/env bash
set -euo pipefail

BIN="${1:-./sense}"
if [ ! -x "$BIN" ]; then
    echo "error: binary not executable: $BIN" >&2
    exit 1
fi

TMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TMP_DIR"' EXIT

PGM_PATH="$TMP_DIR/sample.pgm"
WAV_PATH="$TMP_DIR/sample.wav"
CSV_PATH="$TMP_DIR/out.csv"
JSON_PATH="$TMP_DIR/out.json"

# 1. Generate real P5 PGM (8x8, left half 0, right half 220)
python3 - <<'PY' "$PGM_PATH"
import sys
path = sys.argv[1]
w, h = 8, 8
header = f"P5\n{w} {h}\n255\n".encode("ascii")
pixels = bytes(0 if x < 4 else 220 for _ in range(h) for x in range(w))
with open(path, "wb") as f:
    f.write(header + pixels)
PY

# 2. Generate real PCM 16-bit mono WAV (16000 Hz, 8 samples matching demo energy profile)
python3 - <<'PY' "$WAV_PATH"
import struct, sys
path = sys.argv[1]
samples = [1000, -1000, 2000, -2000, 4000, -4000, 500, -500]
pcm = struct.pack("<" + "h" * len(samples), *samples)
sample_rate = 16000
channels = 1
bits = 16
byte_rate = sample_rate * channels * bits // 8
block_align = channels * bits // 8
data_size = len(pcm)
riff_size = 36 + data_size
hdr = struct.pack(
    "<4sI4s4sIHHIIHH4sI",
    b"RIFF", riff_size, b"WAVE",
    b"fmt ", 16, 1, channels, sample_rate, byte_rate, block_align, bits,
    b"data", data_size,
)
with open(path, "wb") as f:
    f.write(hdr + pcm)
PY

# 3. Run CLI with real files
"$BIN" \
    --pgm "$PGM_PATH" \
    --wav "$WAV_PATH" \
    --csv "$CSV_PATH" \
    --json "$JSON_PATH" \
    --thresh 128 \
    --vad-thresh 0.005 \
    --frame-len 4 \
    --hop-len 2

# 4. Verify CSV & JSON outputs
test -s "$CSV_PATH"
test -s "$JSON_PATH"

grep -q "pgm_mean,edge_mean,edge_on,wav_sample_rate" "$CSV_PATH"
grep -q "110.000000,63.750000,16,16000,1,16," "$CSV_PATH"
grep -q '"sample_rate": 16000' "$JSON_PATH"
grep -q '"vad_active_frames": 2' "$JSON_PATH"

echo "integration_cli.sh: PASS"
