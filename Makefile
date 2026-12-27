CC ?= gcc
CFLAGS := -std=c11 -O3 -Wall -Wextra -Werror -Iinclude
LDFLAGS := -lm

SRCS := src/main.c src/vision.c src/audio.c src/export.c
OBJS := $(SRCS:.c=.o)
TARGET := sense

.PHONY: all test asan clean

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
