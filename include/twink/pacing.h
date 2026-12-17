#ifndef TWINK_PACING_H
#define TWINK_PACING_H

#include <stdint.h>

/* NTSC 240-line Bemani Twinkle cabinet VBlank rate (~59.8261 Hz) and 44.1 kHz audio clock. */
enum {
    TWINK_AUDIO_RATE = 44100,
    TWINK_VBLANK_NUM = 598261,
    TWINK_VBLANK_DEN = 10000,
    TWINK_AUDIO_MAX_FRAMES = (TWINK_AUDIO_RATE * TWINK_VBLANK_DEN + TWINK_VBLANK_NUM - 1) / TWINK_VBLANK_NUM
};

enum {
    TWINK_TICK_NS = (1000000000ULL * TWINK_VBLANK_DEN + TWINK_VBLANK_NUM / 2) / TWINK_VBLANK_NUM
};

/* Center frame presentation inside the audio queue's one-tick refill window. */
static inline uint64_t twink_next_deadline(uint64_t deadline, uint64_t now) {
    if (!deadline || now >= deadline + TWINK_TICK_NS) {
        return now + TWINK_TICK_NS / 2;
    }
    return deadline + TWINK_TICK_NS;
}

#endif /* TWINK_PACING_H */
