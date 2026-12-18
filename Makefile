CC ?= cc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra -Wpedantic -Iinclude
LDFLAGS ?= -lm

VERSION := 0.2.0
PREFIX ?= /usr/local
LIBDIR ?= $(PREFIX)/lib
INCLUDEDIR ?= $(PREFIX)/include
PKGCONFIGDIR ?= $(LIBDIR)/pkgconfig

BUILD := build
LIB := $(BUILD)/libtwink.a
DESKTOP_LIB := $(BUILD)/libtwink_desktop.a
PC := $(BUILD)/libtwink.pc
OBJS := $(BUILD)/audio.o $(BUILD)/gpu.o $(BUILD)/io.o $(BUILD)/dvd.o $(BUILD)/movie.o
DESKTOP_OBJS := $(BUILD)/display.o $(BUILD)/desktop.o

SDL3_CFLAGS ?= $(shell pkg-config --cflags sdl3 2>/dev/null)
SDL3_LIBS ?= $(shell pkg-config --libs sdl3 2>/dev/null)
FFMPEG_CFLAGS ?= $(shell pkg-config --cflags libavformat libavcodec libavutil libswscale 2>/dev/null)
FFMPEG_LIBS ?= $(shell pkg-config --libs libavformat libavcodec libavutil libswscale 2>/dev/null)

.PHONY: all desktop test install clean

all: $(LIB) $(PC)

desktop: $(LIB) $(DESKTOP_LIB)

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/movie.o: src/movie.c | $(BUILD)
	$(CC) $(CFLAGS) $(if $(strip $(FFMPEG_LIBS)),-DTWINK_WITH_FFMPEG $(FFMPEG_CFLAGS),) -c $< -o $@

$(BUILD)/display.o: src/display.c | $(BUILD)
	$(CC) $(CFLAGS) $(SDL3_CFLAGS) -c $< -o $@

$(BUILD)/desktop.o: src/desktop.c | $(BUILD)
	$(CC) $(CFLAGS) $(SDL3_CFLAGS) -c $< -o $@

$(BUILD)/%.o: src/%.c | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(LIB): $(OBJS)
	ar rcs $@ $^

$(DESKTOP_LIB): $(DESKTOP_OBJS)
	ar rcs $@ $^

$(PC): libtwink.pc.in | $(BUILD)
	sed -e 's|@PREFIX@|$(PREFIX)|g' \
	    -e 's|@LIBDIR@|$(LIBDIR)|g' \
	    -e 's|@INCLUDEDIR@|$(INCLUDEDIR)|g' \
	    -e 's|@VERSION@|$(VERSION)|g' $< > $@

$(BUILD)/test_twink: tests/test_twink.c $(LIB)
	$(CC) $(CFLAGS) $< $(LIB) $(FFMPEG_LIBS) $(LDFLAGS) -o $@

test: $(BUILD)/test_twink
	./$(BUILD)/test_twink

install: $(LIB) $(PC)
	install -d "$(DESTDIR)$(LIBDIR)" "$(DESTDIR)$(INCLUDEDIR)/twink" "$(DESTDIR)$(PKGCONFIGDIR)"
	install -m 644 $(LIB) "$(DESTDIR)$(LIBDIR)/libtwink.a"
	if [ -f "$(DESKTOP_LIB)" ]; then install -m 644 "$(DESKTOP_LIB)" "$(DESTDIR)$(LIBDIR)/libtwink_desktop.a"; fi
	install -m 644 include/twink/*.h "$(DESTDIR)$(INCLUDEDIR)/twink/"
	install -m 644 $(PC) "$(DESTDIR)$(PKGCONFIGDIR)/libtwink.pc"

clean:
	rm -rf $(BUILD)
