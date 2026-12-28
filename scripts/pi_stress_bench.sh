#!/usr/bin/env bash
set -euo pipefail

# Raspberry Pi stress & timing benchmark (~60-130s on 4-core ARM64).
# Pi notes:
# - I/O: batch CSV/JSON writes + setvbuf in src/export.c to reduce SD/SSD wear.
# - ISA: keep portable C11 core; guard any NEON kernels behind feature macros.
# - Thermals: keep JOBS bounded under ASan/UBSan to avoid sustained throttling.

REPO_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
JOBS="${JOBS:-4}"
FUZZ_ITERS="${FUZZ_ITERS:-5000}"
SOAK_ITERS="${SOAK_ITERS:-1800}"
WORK="${TMPDIR:-$HOME}/c_sense_pi_stress_$$"
FAIL_DIR="${TMPDIR:-$HOME}/c_sense_pi_fails_$(date +%Y%m%d_%H%M%S)"

mkdir -p "$WORK/cases" "$WORK/out"
trap 'rm -rf "$WORK"' EXIT

now_ns() { python3 -c 'import time; print(time.monotonic_ns())'; }
step() {
  local label="$1"; shift
  local t0 t1 ms
  t0="$(now_ns)"; "$@"; t1="$(now_ns)"
  ms=$(( (t1 - t0) / 1000000 ))
  printf "STEP %-16s %8d ms  (clock=%s)\n" "$label" "$ms" "$(date '+%H:%M:%S')"
}

START_CLOCK="$(date '+%H:%M:%S')"
START_NS="$(now_ns)"
echo "PI_STRESS_START clock=$START_CLOCK jobs=$JOBS fuzz=$FUZZ_ITERS soak=$SOAK_ITERS"

step "build_bins" bash -c '
  set -euo pipefail
  cd "'"$REPO_DIR"'"
  make -j"$(nproc)" >/dev/null
  SRCS=""
  for s in src/main.c src/vision.c src/audio.c src/export.c; do [ -f "$s" ] && SRCS="$SRCS $s"; done
  cc -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -Iinclude $SRCS -o "'"$WORK/sense_asan"'" -lm
'

step "gen_inputs" env WORK_CASES="$WORK/cases" FUZZ_N="$FUZZ_ITERS" python3 - <<'PY'
import math, os, random, struct, wave
from pathlib import Path
d = Path(os.environ["WORK_CASES"]); n = int(os.environ["FUZZ_N"]); rng = random.Random(2026122899)
with wave.open(str(d / "ok.wav"), "wb") as w:
    w.setnchannels(1); w.setsampwidth(2); w.setframerate(16000)
    w.writeframes(b"".join(struct.pack("<h", max(-32768, min(32767, int(17000*math.sin(i*0.13))))) for i in range(48000)))
(d / "ok.pgm").write_bytes(b"P5\n256 256\n255\n" + bytes((i*17 + (i>>6)*3) & 255 for i in range(256*256)))
base_pgm = (d / "ok.pgm").read_bytes(); base_wav = (d / "ok.wav").read_bytes()
for i in range(n):
    is_pgm = (i % 2 == 0)
    buf = bytearray(base_pgm if is_pgm else base_wav)
    mode = i % 6
    if mode == 0: buf = bytearray(b"\x00" * rng.randint(1, 512))
    elif mode == 1: buf = buf[:rng.randint(1, 64)]
    elif mode == 2:
        for pos in range(min(64, len(buf))):
            if rng.random() < 0.4: buf[pos] = rng.choice([0, 1, 2, 127, 255])
    elif mode == 3: buf.extend(rng.randbytes(rng.randint(1, 2048)))
    elif mode == 4:
        for _ in range(rng.randint(8, 48)): buf[rng.randrange(len(buf))] ^= (1 << rng.randrange(8))
    else:
        for _ in range(rng.randint(4, 32)): buf[rng.randrange(len(buf))] = rng.randrange(256)
    (d / f"p_{i:04d}.{'pgm' if is_pgm else 'wav'}").write_bytes(buf)
PY

step "fuzz_asan_pi" bash -c '
  set -euo pipefail
  run_set() {
    local pat="$1" flag="$2" t_a t_b
    t_a="$(python3 -c "import time; print(time.monotonic_ns())")"
    find "'"$WORK/cases"'" -name "$pat" -print0 | xargs -0 -n 1 -P "'"$JOBS"'" bash -c '\''
      f="$1"; bin="$2"; flag="$3"; outd="$4"; logd="$5"
      base="$(basename "$f")"; csv="$outd/${base}.csv"; js="$outd/${base}.json"
      set +e
      out=$(ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$bin" "$flag" "$f" --csv "$csv" --json "$js" 2>&1)
      rc=$?
      set -e
      rm -f -- "$csv" "$js"
      if echo "$out" | grep -qE "ERROR: AddressSanitizer|runtime error:|FORTIFY:" || [ "$rc" -gt 127 ]; then
        mkdir -p "$logd"; cp -- "$f" "$logd/$base"; printf "%s\n" "$out" > "$logd/${base}.log"; exit 1
      fi
    '\'' _ {} "'"$WORK/sense_asan"'" "$flag" "'"$WORK/out"'" "'"$FAIL_DIR"'"
    t_b="$(python3 -c "import time; print(time.monotonic_ns())")"
    echo $(( (t_b - t_a) / 1000000 ))
  }
  printf "  SUB-FUZZ pgm=%s ms | wav=%s ms\n" "$(run_set "p_*.pgm" "--pgm")" "$(run_set "p_*.wav" "--wav")"
'

step "soak_export_io" env BIN_PATH="$REPO_DIR/sense" WORK_DIR="$WORK" JOBS_N="$JOBS" SOAK_N="$SOAK_ITERS" python3 - <<'PY'
import os, statistics, subprocess, time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
bin_path = os.environ["BIN_PATH"]; work = Path(os.environ["WORK_DIR"])
pgm = str(work / "cases/ok.pgm"); wav = str(work / "cases/ok.wav"); out = work / "out"
jobs = int(os.environ["JOBS_N"]); iters = int(os.environ["SOAK_N"])
def one(i):
    csv = out / f"s_{i}.csv"; js = out / f"s_{i}.json"
    t0 = time.monotonic_ns()
    p = subprocess.run([bin_path, "--pgm", pgm, "--wav", wav, "--csv", str(csv), "--json", str(js)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    ms = (time.monotonic_ns() - t0) / 1e6
    ok = (p.returncode == 0 and csv.exists() and js.exists() and csv.stat().st_size > 0 and js.stat().st_size > 0)
    csv.unlink(missing_ok=True); js.unlink(missing_ok=True)
    return (0 if ok else 1), ms
with ThreadPoolExecutor(max_workers=jobs) as ex:
    res = list(ex.map(one, range(iters)))
lats = sorted(ms for _, ms in res); bad = sum(1 for r, _ in res if r != 0)
print(f"  SOAK_IO n={len(lats)} bad={bad} avg={statistics.mean(lats):.2f}ms p50={lats[len(lats)//2]:.2f}ms p95={lats[int(0.95*(len(lats)-1))]:.2f}ms p99={lats[int(0.99*(len(lats)-1))]:.2f}ms max={lats[-1]:.2f}ms")
PY

END_NS="$(now_ns)"; END_CLOCK="$(date '+%H:%M:%S')"
FAIL_CNT="$(find "$FAIL_DIR" -type f 2>/dev/null | wc -l | tr -d ' ')"
printf "PI_STRESS_DONE start=%s end=%s elapsed_ms=%d fails=%s\n" "$START_CLOCK" "$END_CLOCK" $(( (END_NS - START_NS) / 1000000 )) "$FAIL_CNT"
[ "$FAIL_CNT" -eq 0 ]
