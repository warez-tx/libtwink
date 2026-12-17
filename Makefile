CC ?= cc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra -Wpedantic -Iinclude
LDFLAGS ?= -lm

BUILD := build
LIB := $(BUILD)/libtwink.a
OBJS := $(BUILD)/audio.o $(BUILD)/gpu.o $(BUILD)/io.o

.PHONY: all test clean

all: $(LIB)

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/%.o: src/%.c | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(LIB): $(OBJS)
	ar rcs $@ $^

$(BUILD)/test_twink: tests/test_twink.c $(LIB)
	$(CC) $(CFLAGS) $< $(LIB) $(LDFLAGS) -o $@

test: $(BUILD)/test_twink
	./$(BUILD)/test_twink

clean:
	rm -rf $(BUILD)
