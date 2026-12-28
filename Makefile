CC ?= gcc
CPPFLAGS += -Iinclude
CFLAGS ?= -std=c11 -O3 -Wall -Wextra -Werror
LDFLAGS := -lm

SRCS := src/main.c src/vision.c src/audio.c src/export.c
OBJS := $(SRCS:.c=.o)
TARGET := sense

.PHONY: integration-test all test asan clean

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

src/%.o: src/%.c include/sense.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

test: $(TARGET)
	./$(TARGET)

asan:
	$(CC) $(CPPFLAGS) -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined $(SRCS) -o sense_asan $(LDFLAGS)
	./sense_asan

clean:
	rm -f $(OBJS) $(TARGET) sense_asan

integration-test: all regression-guards
	@BIN=""; \
	for c in ./sense ./build/sense ./bin/sense; do \
		if [ -x "$$c" ]; then BIN="$$c"; break; fi; \
	done; \
	if [ -z "$$BIN" ]; then echo "error: sense binary not found" >&2; exit 1; fi; \
	bash tests/integration_cli.sh "$$BIN"

.PHONY: regression-guards
regression-guards: all
	@set -eu; \
	TMP_OUT="$$(mktemp -d "$${TMPDIR:-$HOME/tmp}/sense_reg.XXXXXX")"; \
	trap 'rm -rf "$$TMP_OUT"' EXIT; \
	for args in "--pgm tests/fixtures/p5_huge_dim.pgm" "--pgm tests/fixtures/corrupt.pgm" "--wav tests/fixtures/empty.wav"; do \
	  set +e; \
	  ./sense $$args --csv "$$TMP_OUT/out.csv" --json "$$TMP_OUT/out.json" >"$$TMP_OUT/run.log" 2>&1; \
	  rc=$$?; \
	  set -e; \
	  if [ "$$rc" -eq 0 ]; then \
	    echo "FAIL: expected non-zero exit for $$args"; \
	    exit 1; \
	  fi; \
	  if grep -qE "ERROR: AddressSanitizer|runtime error:|FORTIFY:" "$$TMP_OUT/run.log"; then \
	    echo "FAIL: sanitizer/fortify error for $$args"; \
	    cat "$$TMP_OUT/run.log"; \
	    exit 1; \
	  fi; \
	done; \
	echo "REGRESSION_GUARDS: PASS"

# --- Raspberry Pi / aarch64 NEON profile ---
PI_CC ?= aarch64-linux-gnu-gcc
PI_BASE_CFLAGS ?= -std=c11 -O3 -Wall -Wextra -Werror
PI_NEON_CFLAGS ?= $(PI_BASE_CFLAGS) -march=armv8-a+simd -DSENSE_HAVE_NEON=1
PI_LDFLAGS ?= -lm

.PHONY: pi-neon pi-check
pi-neon:
	@set -euo pipefail; \
	HOST_ARCH="$$(uname -m)"; \
	CC_BIN="$(PI_CC)"; \
	if [ "$$HOST_ARCH" = "aarch64" ] || [ "$$HOST_ARCH" = "arm64" ]; then \
		CC_BIN="$${CC:-cc}"; \
	elif ! command -v "$$CC_BIN" >/dev/null 2>&1; then \
		echo "SKIP pi-neon: $$CC_BIN not found on $$HOST_ARCH" >&2; \
		exit 0; \
	fi; \
	SRCS=""; \
	for s in src/main.c src/vision.c src/audio.c src/export.c; do \
		[ -f "$$s" ] && SRCS="$$SRCS $$s"; \
	done; \
	echo "BUILD pi-neon (arch=$$HOST_ARCH cc=$$CC_BIN)"; \
	"$$CC_BIN" $(CPPFLAGS) $(PI_NEON_CFLAGS) $$SRCS -o sense_pi_neon $(PI_LDFLAGS)

pi-check: pi-neon
	@set -euo pipefail; \
	$(MAKE) -j"$$(nproc)" CFLAGS="-std=c11 -O3 -Wall -Wextra -Werror" >/dev/null; \
	HOST_ARCH="$$(uname -m)"; \
	if [ -x ./sense_pi_neon ] && { [ "$$HOST_ARCH" = "aarch64" ] || [ "$$HOST_ARCH" = "arm64" ]; }; then \
		./sense_pi_neon --help >/dev/null; \
	fi
