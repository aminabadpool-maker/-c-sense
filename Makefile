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

integration-test: all
	@BIN=""; \
	for c in ./sense ./build/sense ./bin/sense; do \
		if [ -x "$$c" ]; then BIN="$$c"; break; fi; \
	done; \
	if [ -z "$$BIN" ]; then echo "error: sense binary not found" >&2; exit 1; fi; \
	bash tests/integration_cli.sh "$$BIN"
