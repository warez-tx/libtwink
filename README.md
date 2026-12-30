# libtwink

Shared Bemani Twinklele hardware and desktop platform library for Beatmania IIDX ports (`doubledix`, `doubledix-2nd`, `doubledix-3rd`, and future Twinklele Styles).

## Retail table verification

`python3 tests/check_retail_tables.py --root PATH` is an opt-in check for desktop-port
repositories. Each port owns `port/retail-tables.json`, including its retail
EXE SHA-1 and each covered C initializer's source, symbol, PSX address, count
and layout. `--exe PATH` overrides the default `assets/FIREBALL.EXE`.

The checker handles flat literal arrays: scalar little-endian integer formats
`b/B`, `h/H`, `i/I` (8/16/32-bit signed/unsigned), `string` for PSX pointers
to NUL-terminated bytes, and `function` for pointers checked against the
port's `function_symbols` relink report. Omitted initializers fail even if
the C compiler would zero-fill the rest of the array. This is not a C
preprocessor and does not verify runtime-loaded tables, host ABI layout, or
reachability. Keep those checks in the native port tests. No retail binary
or extracted table data needs to be added to this repository.


## Modules

- **`twinkle/pacing.h`**: NTSC 240-line Twinklele VBlank clock (`59.8261 Hz`) and 44.1 kHz audio refill deadline helper (`twinkle_next_deadline`).
- **`twinkle/audio.h` (`src/audio.c`)**: RF5C400 + 68000 sound-board mixer with configurable HDD bank geometry (`TwinkleAudioConfig`), sign-magnitude PCM decoding, interleaved stereo + pan + pitch resampling, silent-loop tail stripping, looping BGM voice deduplication, `0x08`/`0x51`/`0x52` IO commands, and built-in synth fallback.
- **`twinkle/io.h` (`src/io.c`)**: 9-column 14-segment Twinklele LED marquee decoder (`0x1000` packets), cabinet 1P/2P control/turntable/VEFX/effector bitmasks and edge tracking, and atomic backup RAM / EEPROM file persistence.
- **`twinkle/gpu.h` (`src/gpu.c`)**: 640×240 PSX ordering-table primitive rasterizer (`LINE_F2` + translucent/opaque rectangles) and 24-bit BMP screenshot export.
- **`twinkle/keyboard.h`**: Optional header-only SDL3 scancode mapping for standard 1P/2P 7-key Twinklele layouts.

## Build and test

With Make:

```sh
make test
make test-desktop  # SDL3 + FreeType, dummy video and audio drivers
```

With CMake:

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

## Integration

Add `libtwink` as a git submodule or CMake `add_subdirectory()` / `FetchContent` dependency and link `twink::twink`.

Ports using `twinkle_desktop_run` accept `--volume PERCENT` (0 to 100,
default 100). For example, `./run --volume 10` sets the SDL output to 10%
without changing the game mixer or timing. Press `4` to toggle mute;
unmuting restores the configured volume.

### Read-only state inspector

For `--debug`, set `TwinkleDesktopApp.debug_state` to a stable native object
and `debug_root` to its `TwinkleDebugField` layout. Both must outlive the
desktop loop. Use `offsetof` and `sizeof` for each member; pointers are
shown as addresses, not followed. Structs and arrays expand on demand.
An optional scalar `label` callback receives the displayed root (including
frozen snapshots) and integer value. Return a name to display `NAME (value)`
or `NULL` for the raw number. Values outside `int64_t` remain numeric.
Only visible rows are sampled on the SDL thread at 10 Hz. Freeze copies
the object once without pausing the game. Escape closes the focused window.
Drag either divider in the Field / Type / Value header to resize the columns.
Combine `--debug` and `--float` to keep both the game and the inspector
above ordinary windows.

The Make and CMake desktop builds detect FreeType. For ports building
`desktop.c` directly, define `TWINKLE_WITH_FREETYPE` and link `freetype2`
via pkg-config. The inspector uses a local monospace font (Menlo on macOS,
JetBrains Mono or DejaVu Sans Mono on Linux, Consolas on Windows). Set
`TWINKLE_DEBUG_FONT` to override the font file. Without FreeType only the
inspector is unavailable.
