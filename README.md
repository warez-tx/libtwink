# libtwink

Shared Bemani Twinkle hardware and desktop platform library for Beatmania IIDX ports (`doubledix`, `doubledix-2nd`, `doubledix-3rd`, and future Twinkle Styles).

## Modules

- **`twink/pacing.h`**: NTSC 240-line Twinkle VBlank clock (`59.8261 Hz`) and 44.1 kHz audio refill deadline helper (`twink_next_deadline`).
- **`twink/audio.h` (`src/audio.c`)**: RF5C400 + 68000 sound-board mixer with configurable HDD bank geometry (`TwinkAudioConfig`), sign-magnitude PCM decoding, interleaved stereo + pan + pitch resampling, silent-loop tail stripping, looping BGM voice deduplication, `0x08`/`0x51`/`0x52` IO commands, and built-in synth fallback.
- **`twink/io.h` (`src/io.c`)**: 9-column 14-segment Twinkle LED marquee decoder (`0x1000` packets), cabinet 1P/2P control/turntable/VEFX/effector bitmasks and edge tracking, and atomic backup RAM / EEPROM file persistence.
- **`twink/gpu.h` (`src/gpu.c`)**: 640×240 PSX ordering-table primitive rasterizer (`LINE_F2` + translucent/opaque rectangles) and 24-bit BMP screenshot export.
- **`twink/keyboard.h`**: Optional header-only SDL3 scancode mapping for standard 1P/2P 7-key Twinkle layouts.

## Build and test

With Make:

```sh
make test
```

With CMake:

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

## Integration

Add `libtwink` as a git submodule or CMake `add_subdirectory()` / `FetchContent` dependency and link `twink::twink`.
