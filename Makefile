CC ?= gcc
CFLAGS := -std=c11 -O3 -Wall -Wextra -Werror -Iinclude
LDFLAGS := -lm

SRCS := src/main.c src/vision.c src/audio.c src/export.c
OBJS := $(SRCS:.c=.o)
TARGET := sense

.PHONY: integration-test all test asan clean

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

src/%.o: src/%.c include/sense.h
	$(CC) $(CFLAGS) -c $< -o $@

test: $(TARGET)
	./$(TARGET)

asan:
	$(CC) -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -Iinclude $(SRCS) -o sense_asan $(LDFLAGS)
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
	TMP_OUT="$$(mktemp -d "$${TMPDIR:-/tmp}/sense_reg.XXXXXX")"; \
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