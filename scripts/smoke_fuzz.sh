#!/usr/bin/env bash
set -euo pipefail

REPO_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
FUZZ_ITERS="${FUZZ_ITERS:-240}"
JOBS="${JOBS:-4}"
RUN_ASAN="${RUN_ASAN:-1}"
WORK="${TMPDIR:-$HOME}/c_sense_smoke_$$"

cd -- "$REPO_DIR"
rm -rf "$WORK" && mkdir -p "$WORK/cases" "$WORK/fails"
trap 'rm -rf "$WORK"' EXIT

now_ns() {
  python3 -c 'import time; print(time.monotonic_ns())'
}

t0=$(now_ns)

# 1. Smoke روی فیکسچرهای دائمی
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

# 2. تولید سریع کیس‌های جهشی کوچک
python3 - <<PY
import os, random, struct, wave

d = "$WORK/cases"
rng = random.Random(20261228)

with wave.open(f"{d}/base.wav", "wb") as w:
    w.setnchannels(1); w.setsampwidth(2); w.setframerate(16000)
    w.writeframes(struct.pack("<800h", *([1200] * 800)))

base_pgm = b"P5\n32 32\n255\n" + bytes((i * 7) & 255 for i in range(32 * 32))
base_wav = open(f"{d}/base.wav", "rb").read()

for i in range(int("$FUZZ_ITERS")):
    is_pgm = (i % 2 == 0)
    buf = bytearray(base_pgm if is_pgm else base_wav)
    if i % 3 == 0:
        buf = buf[:rng.randint(1, min(64, len(buf)))]
    else:
        for _ in range(rng.randint(1, 16)):
            pos = rng.randrange(len(buf))
            buf[pos] = rng.randrange(256)
    ext = "pgm" if is_pgm else "wav"
    open(f"{d}/f_{i:04d}.{ext}", "wb").write(buf)
PY

# 3. فازینگ روی ریلیز
find "$WORK/cases" -type f -print0 | xargs -0 -n 1 -P "$JOBS" bash -c '
  f="$1"
  work="$2"
  flag="--pgm"
  case "$f" in *.wav) flag="--wav" ;; esac
  set +e
  "$3/sense" "$flag" "$f" --csv /dev/null --json /dev/null >"$work/rel.log" 2>&1
  rc=$?
  set -e
  if [ "$rc" -gt 127 ]; then
    cp -- "$f" "$work/fails/rel_$(basename "$f")"
  fi
' _ {} "$WORK" "$REPO_DIR"

# 4. فازینگ اختیاری زیر ASan+UBSan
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
    f="$1"
    work="$2"
    bin_path="$3"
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
