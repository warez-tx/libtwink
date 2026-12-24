CC ?= cc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra -Wpedantic -Iinclude
LDFLAGS ?= -lm

VERSION := 0.3.0
PREFIX ?= /usr/local
LIBDIR ?= $(PREFIX)/lib
INCLUDEDIR ?= $(PREFIX)/include
PKGCONFIGDIR ?= $(LIBDIR)/pkgconfig

BUILD := build
LIB := $(BUILD)/libtwink.a
DESKTOP_LIB := $(BUILD)/libtwink_desktop.a
PC := $(BUILD)/libtwink.pc
OBJS := $(BUILD)/audio.o $(BUILD)/gpu.o $(BUILD)/io.o $(BUILD)/dvd.o $(BUILD)/movie.o $(BUILD)/cli.o
DESKTOP_OBJS := $(BUILD)/display.o $(BUILD)/desktop.o

SDL3_CFLAGS ?= $(shell pkg-config --cflags sdl3 2>/dev/null)
SDL3_LIBS ?= $(shell pkg-config --libs sdl3 2>/dev/null)
FREETYPE_LIBS ?= $(shell pkg-config --libs freetype2 2>/dev/null)
FREETYPE_CFLAGS ?= $(if $(strip $(FREETYPE_LIBS)),-DTWINKLE_WITH_FREETYPE $(shell pkg-config --cflags freetype2))
FFMPEG_CFLAGS ?= $(shell pkg-config --cflags libavformat libavcodec libavutil libswscale 2>/dev/null)
FFMPEG_LIBS ?= $(shell pkg-config --libs libavformat libavcodec libavutil libswscale 2>/dev/null)

.PHONY: all desktop test test-desktop install clean

all: $(LIB) $(PC)

desktop: $(LIB) $(DESKTOP_LIB)

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/movie.o: src/movie.c | $(BUILD)
	$(CC) $(CFLAGS) $(if $(strip $(FFMPEG_LIBS)),-DTWINKLE_WITH_FFMPEG $(FFMPEG_CFLAGS),) -c $< -o $@

$(BUILD)/display.o: src/display.c | $(BUILD)
	$(CC) $(CFLAGS) $(SDL3_CFLAGS) -c $< -o $@

$(BUILD)/desktop.o: src/desktop.c src/inspector.h src/inspector_font.h include/twinkle/debug.h include/twinkle/desktop.h include/twinkle/cli.h | $(BUILD)
	$(CC) $(CFLAGS) $(SDL3_CFLAGS) $(FREETYPE_CFLAGS) -c $< -o $@

$(BUILD)/%.o: src/%.c | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/cli.o: include/twinkle/cli.h

$(LIB): $(OBJS)
	ar rcs $@ $^

$(DESKTOP_LIB): $(DESKTOP_OBJS)
	ar rcs $@ $^

$(PC): libtwink.pc.in | $(BUILD)
	sed -e 's|@PREFIX@|$(PREFIX)|g' \
	    -e 's|@LIBDIR@|$(LIBDIR)|g' \
	    -e 's|@INCLUDEDIR@|$(INCLUDEDIR)|g' \
	    -e 's|@VERSION@|$(VERSION)|g' $< > $@

$(BUILD)/test_twinkle: tests/test_twinkle.c $(LIB)
	$(CC) $(CFLAGS) $< $(LIB) $(FFMPEG_LIBS) $(LDFLAGS) -o $@

test: $(BUILD)/test_twinkle
	./$(BUILD)/test_twinkle

$(BUILD)/test_inspector: tests/test_inspector.c $(DESKTOP_LIB) $(LIB)
	$(CC) $(CFLAGS) $(SDL3_CFLAGS) $(FREETYPE_CFLAGS) $^ $(SDL3_LIBS) $(FREETYPE_LIBS) $(FFMPEG_LIBS) $(LDFLAGS) -o $@

test-desktop: $(BUILD)/test_inspector
	SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy ./$(BUILD)/test_inspector

install: $(LIB) $(PC)
	install -d "$(DESTDIR)$(LIBDIR)" "$(DESTDIR)$(INCLUDEDIR)/twinkle" "$(DESTDIR)$(PKGCONFIGDIR)"
	install -m 644 $(LIB) "$(DESTDIR)$(LIBDIR)/libtwink.a"
	if [ -f "$(DESKTOP_LIB)" ]; then install -m 644 "$(DESKTOP_LIB)" "$(DESTDIR)$(LIBDIR)/libtwink_desktop.a"; fi
	install -m 644 include/twinkle/*.h "$(DESTDIR)$(INCLUDEDIR)/twinkle/"
	install -m 644 $(PC) "$(DESTDIR)$(PKGCONFIGDIR)/libtwink.pc"

clean:
	rm -rf $(BUILD)
