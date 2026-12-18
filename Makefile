CC ?= cc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra -Wpedantic -Iinclude
LDFLAGS ?= -lm

VERSION := 0.1.0
PREFIX ?= /usr/local
LIBDIR ?= $(PREFIX)/lib
INCLUDEDIR ?= $(PREFIX)/include
PKGCONFIGDIR ?= $(LIBDIR)/pkgconfig

BUILD := build
LIB := $(BUILD)/libtwink.a
PC := $(BUILD)/libtwink.pc
OBJS := $(BUILD)/audio.o $(BUILD)/gpu.o $(BUILD)/io.o

.PHONY: all test install clean

all: $(LIB) $(PC)

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/%.o: src/%.c | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(LIB): $(OBJS)
	ar rcs $@ $^

$(PC): libtwink.pc.in | $(BUILD)
	sed -e 's|@PREFIX@|$(PREFIX)|g' \
	    -e 's|@LIBDIR@|$(LIBDIR)|g' \
	    -e 's|@INCLUDEDIR@|$(INCLUDEDIR)|g' \
	    -e 's|@VERSION@|$(VERSION)|g' $< > $@

$(BUILD)/test_twink: tests/test_twink.c $(LIB)
	$(CC) $(CFLAGS) $< $(LIB) $(LDFLAGS) -o $@

test: $(BUILD)/test_twink
	./$(BUILD)/test_twink

install: $(LIB) $(PC)
	install -d "$(DESTDIR)$(LIBDIR)" "$(DESTDIR)$(INCLUDEDIR)/twink" "$(DESTDIR)$(PKGCONFIGDIR)"
	install -m 644 $(LIB) "$(DESTDIR)$(LIBDIR)/libtwink.a"
	install -m 644 include/twink/*.h "$(DESTDIR)$(INCLUDEDIR)/twink/"
	install -m 644 $(PC) "$(DESTDIR)$(PKGCONFIGDIR)/libtwink.pc"

clean:
	rm -rf $(BUILD)
