#!/usr/bin/env bash
set -euo pipefail

REPO_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
MODE="${MODE:-smoke}"
JOBS="${JOBS:-4}"
FUZZ_ITERS="${FUZZ_ITERS:-240}"
BURST_ITERS="${BURST_ITERS:-1500}"
RUN_ASAN="${RUN_ASAN:-1}"

cd -- "$REPO_DIR"

now_ns() {
  python3 -c 'import time; print(time.monotonic_ns())'
}

if [ "$MODE" = "brutal" ]; then
  BWORK="${TMPDIR:-$HOME}/c_sense_brutal_$$"
  mkdir -p "$BWORK/cases" "$BWORK/fails"
  trap 'rm -rf "$BWORK"' EXIT

  START_CLOCK="$(date '+%H:%M:%S')"
  START_NS="$(now_ns)"

  bstep() {
    local name="$1"; shift
    local t0 t1 ms
    t0="$(now_ns)"
    "$@"
    t1="$(now_ns)"
    ms=$(( (t1 - t0) / 1000000 ))
    printf "STEP %-12s %8d ms  (at %s)\n" "$name" "$ms" "$(date '+%H:%M:%S')"
  }

  b_build() {
    make -j"$(nproc)" >/dev/null
    local SRCS="" s
    for s in src/main.c src/vision.c src/audio.c src/export.c; do
      [ -f "$s" ] && SRCS="$SRCS $s"
    done
    cc -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
       -Iinclude $SRCS -o "$BWORK/sense_asan" -lm
  }

  b_gen() {
    BWORK_DIR="$BWORK" FUZZ_N="$FUZZ_ITERS" python3 - <<'PY'
import math, os, random, struct, wave
d = os.environ["BWORK_DIR"] + "/cases"
n = int(os.environ["FUZZ_N"])
rng = random.Random(20261228)
with wave.open(f"{d}/ok.wav", "wb") as w:
    w.setnchannels(1); w.setsampwidth(2); w.setframerate(16000)
    w.writeframes(b"".join(struct.pack("<h", max(-32768, min(32767, int(16000*math.sin(i*0.1))))) for i in range(48000)))
with open(f"{d}/ok.pgm", "wb") as f:
    f.write(b"P5\n256 256\n255\n" + bytes((i*11 + (i>>7)*3) & 255 for i in range(256*256)))
base_pgm = open(f"{d}/ok.pgm", "rb").read()
base_wav = open(f"{d}/ok.wav", "rb").read()
for i in range(n):
    is_pgm = (i % 2 == 0)
    buf = bytearray(base_pgm if is_pgm else base_wav)
    mode = i % 5
    if mode == 0:
        for _ in range(rng.randint(1, 32)):
            buf[rng.randrange(len(buf))] ^= (1 << rng.randrange(8))
    elif mode == 1:
        buf = buf[:rng.randint(1, 64)]
    elif mode == 2:
        for k in range(min(44, len(buf))):
            if rng.random() < 0.35:
                buf[k] = rng.randrange(256)
    else:
        for _ in range(rng.randint(4, 48)):
            buf[rng.randrange(len(buf))] = rng.randrange(256)
    ext = "pgm" if is_pgm else "wav"
    open(f"{d}/fuzz_{i:04d}.{ext}", "wb").write(buf)
PY
  }

  b_fuzz() {
    local p0 p1 w0 w1
    p0="$(now_ns)"
    find "$BWORK/cases" -name 'fuzz_*.pgm' -print0 | xargs -0 -n 1 -P "$JOBS" bash -c '
      f="$1"; bin="$2"; fails="$3"
      set +e
      out=$(ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$bin" --pgm "$f" --csv /dev/null --json /dev/null 2>&1)
      rc=$?
      set -e
      if echo "$out" | grep -qE "ERROR: AddressSanitizer|runtime error:|FORTIFY:" || [ "$rc" -gt 127 ]; then
        echo "$out" > "$fails/$(basename "$f").log"; exit 1
      fi
    ' _ {} "$BWORK/sense_asan" "$BWORK/fails"
    p1="$(now_ns)"
    w0="$(now_ns)"
    find "$BWORK/cases" -name 'fuzz_*.wav' -print0 | xargs -0 -n 1 -P "$JOBS" bash -c '
      f="$1"; bin="$2"; fails="$3"
      set +e
      out=$(ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$bin" --wav "$f" --csv /dev/null --json /dev/null 2>&1)
      rc=$?
      set -e
      if echo "$out" | grep -qE "ERROR: AddressSanitizer|runtime error:|FORTIFY:" || [ "$rc" -gt 127 ]; then
        echo "$out" > "$fails/$(basename "$f").log"; exit 1
      fi
    ' _ {} "$BWORK/sense_asan" "$BWORK/fails"
    w1="$(now_ns)"
    printf "  SUB-FUZZ pgm=%d ms | wav=%d ms\n" $(( (p1 - p0)/1000000 )) $(( (w1 - w0)/1000000 ))
  }

  b_burst() {
    BIN_PATH="$REPO_DIR/sense" BWORK_DIR="$BWORK" JOBS_N="$JOBS" BURST_N="$BURST_ITERS" python3 - <<'PY'
import os, statistics, subprocess, time
from concurrent.futures import ThreadPoolExecutor
bin_path = os.environ["BIN_PATH"]
pgm = os.environ["BWORK_DIR"] + "/cases/ok.pgm"
wav = os.environ["BWORK_DIR"] + "/cases/ok.wav"
jobs = int(os.environ["JOBS_N"])
iters = int(os.environ["BURST_N"])
def one(_):
    t0 = time.monotonic_ns()
    p = subprocess.run([bin_path, "--pgm", pgm, "--wav", wav, "--csv", "/dev/null", "--json", "/dev/null"],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return p.returncode, (time.monotonic_ns() - t0) / 1e6
with ThreadPoolExecutor(max_workers=jobs) as ex:
    res = list(ex.map(one, range(iters)))
lats = sorted(ms for _, ms in res)
bad = sum(1 for r, _ in res if r != 0)
print(f"  BURST n={len(lats)} bad_rc={bad} avg={statistics.mean(lats):.2f}ms p50={lats[len(lats)//2]:.2f}ms p95={lats[int(0.95*(len(lats)-1))]:.2f}ms p99={lats[int(0.99*(len(lats)-1))]:.2f}ms max={lats[-1]:.2f}ms")
PY
  }

  echo "BRUTAL_START=$START_CLOCK (jobs=$JOBS fuzz=$FUZZ_ITERS burst=$BURST_ITERS)"
  bstep "build" b_build
  bstep "gen_fuzz" b_gen
  bstep "fuzz_asan" b_fuzz
  bstep "burst_rel" b_burst
  END_NS="$(now_ns)"
  END_CLOCK="$(date '+%H:%M:%S')"
  FAIL_CNT="$(find "$BWORK/fails" -type f 2>/dev/null | wc -l | tr -d ' ')"
  printf "BRUTAL_DONE start=%s end=%s elapsed_ms=%d fails=%s\n" "$START_CLOCK" "$END_CLOCK" $(( (END_NS - START_NS)/1000000 )) "$FAIL_CNT"
  [ "$FAIL_CNT" -eq 0 ]
  exit 0
fi

WORK="${TMPDIR:-$HOME}/c_sense_smoke_$$"
rm -rf "$WORK" && mkdir -p "$WORK/cases" "$WORK/fails"
trap 'rm -rf "$WORK"' EXIT

t0=$(now_ns)

smoke_rc=0
for args in \
  "--pgm tests/fixtures/p5_huge_dim.pgm" \
  "--pgm tests/fixtures/corrupt.pgm" \
  "--wav tests/fixtures/empty.wav"
do
  set +e
  ./sense $args --csv "$WORK/out.csv" --json "$WORK/out.json" >"$WORK/smoke.log" 2>&1
  rc=$?
  set -e
  if [ "$rc" -eq 0 ]; then
    echo "SMOKE_FAIL expected non-zero for: $args"
    smoke_rc=1
  fi
done

WORK_CASES="$WORK/cases" FUZZ_N="$FUZZ_ITERS" python3 - <<'PY'
import os, random, struct, wave
d = os.environ["WORK_CASES"]
rng = random.Random(20261228)
with wave.open(f"{d}/base.wav", "wb") as w:
    w.setnchannels(1); w.setsampwidth(2); w.setframerate(16000)
    w.writeframes(struct.pack("<800h", *([1200] * 800)))
base_pgm = b"P5\n32 32\n255\n" + bytes((i * 7) & 255 for i in range(32 * 32))
base_wav = open(f"{d}/base.wav", "rb").read()
for i in range(int(os.environ["FUZZ_N"])):
    is_pgm = (i % 2 == 0)
    buf = bytearray(base_pgm if is_pgm else base_wav)
    if i % 3 == 0:
        buf = buf[:rng.randint(1, min(64, len(buf)))]
    else:
        for _ in range(rng.randint(1, 16)):
            buf[rng.randrange(len(buf))] = rng.randrange(256)
    ext = "pgm" if is_pgm else "wav"
    open(f"{d}/f_{i:04d}.{ext}", "wb").write(buf)
PY

find "$WORK/cases" -type f -print0 | xargs -0 -n 1 -P "$JOBS" bash -c '
  f="$1"; work="$2"; repo="$3"
  flag="--pgm"
  case "$f" in *.wav) flag="--wav" ;; esac
  set +e
  "$repo/sense" "$flag" "$f" --csv /dev/null --json /dev/null >"$work/rel.log" 2>&1
  rc=$?
  set -e
  if [ "$rc" -gt 127 ]; then
    cp -- "$f" "$work/fails/rel_$(basename "$f")"
  fi
' _ {} "$WORK" "$REPO_DIR"

asan_status="SKIP"
if [ "$RUN_ASAN" -eq 1 ]; then
  ASAN_BIN="$WORK/sense_asan"
  SRCS=""
  for s in src/main.c src/vision.c src/audio.c src/export.c; do
    [ -f "$s" ] && SRCS="$SRCS $s"
  done
  cc -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
     -Iinclude $SRCS -o "$ASAN_BIN" -lm
  find "$WORK/cases" -type f -print0 | xargs -0 -n 1 -P "$JOBS" bash -c '
    f="$1"; work="$2"; bin_path="$3"
    flag="--pgm"
    case "$f" in *.wav) flag="--wav" ;; esac
    set +e
    out=$(ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
      "$bin_path" "$flag" "$f" --csv /dev/null --json /dev/null 2>&1)
    rc=$?
    set -e
    if echo "$out" | grep -qE "ERROR: AddressSanitizer|runtime error:|FORTIFY:" || [ "$rc" -gt 127 ]; then
      printf "%s\n" "$out" > "$work/fails/$(basename "$f").log"
    fi
  ' _ {} "$WORK" "$ASAN_BIN"
  asan_status="DONE"
fi

t1=$(now_ns)
elapsed_ms=$(( (t1 - t0) / 1000000 ))
fail_cnt=$(find "$WORK/fails" -type f 2>/dev/null | wc -l | tr -d ' ')
status="PASS"
rc_out=0
if [ "$smoke_rc" -ne 0 ] || [ "$fail_cnt" -ne 0 ]; then
  status="FAIL"
  rc_out=1
fi
printf "SMOKE_FUZZ status=%s rc=%d iters=%d jobs=%d asan=%s fails=%s elapsed_ms=%d\n" \
  "$status" "$rc_out" "$FUZZ_ITERS" "$JOBS" "$asan_status" "$fail_cnt" "$elapsed_ms"
exit "$rc_out"
