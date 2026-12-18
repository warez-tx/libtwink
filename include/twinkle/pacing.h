#ifndef TWINKLE_PACING_H
#define TWINKLE_PACING_H

#include <stdint.h>

/* NTSC 240-line Bemani Twinklele cabinet VBlank rate (~59.8261 Hz) and 44.1 kHz audio clock. */
enum {
    TWINKLE_AUDIO_RATE = 44100,
    TWINKLE_VBLANK_NUM = 598261,
    TWINKLE_VBLANK_DEN = 10000,
    TWINKLE_AUDIO_MAX_FRAMES = (TWINKLE_AUDIO_RATE * TWINKLE_VBLANK_DEN + TWINKLE_VBLANK_NUM - 1) / TWINKLE_VBLANK_NUM
};

enum {
    TWINKLE_TICK_NS = (1000000000ULL * TWINKLE_VBLANK_DEN + TWINKLE_VBLANK_NUM / 2) / TWINKLE_VBLANK_NUM
};

/* Center frame presentation inside the audio queue's one-tick refill window. */
static inline uint64_t twinkle_next_deadline(uint64_t deadline, uint64_t now) {
    if (!deadline || now >= deadline + TWINKLE_TICK_NS) {
        return now + TWINKLE_TICK_NS / 2;
    }
    return deadline + TWINKLE_TICK_NS;
}

/* Exact PCM frame count for VBlank index `tick` (matches cabinet_clock.h). */
static inline unsigned twinkle_pcm_frames(uint64_t tick) {
    uint64_t phase = (tick % TWINKLE_VBLANK_NUM) * TWINKLE_AUDIO_RATE * TWINKLE_VBLANK_DEN;
    return (unsigned)((phase + TWINKLE_AUDIO_RATE * TWINKLE_VBLANK_DEN) / TWINKLE_VBLANK_NUM
                      - phase / TWINKLE_VBLANK_NUM);
}

static inline uint64_t twinkle_ticks_ms(uint64_t ms) {
    return ms * TWINKLE_VBLANK_NUM / (1000ULL * TWINKLE_VBLANK_DEN);
}

static inline unsigned twinkle_refill_ticks(unsigned queued_frames) {
    return queued_frames >= 3u * TWINKLE_AUDIO_MAX_FRAMES
        ? 0u
        : (3u * TWINKLE_AUDIO_MAX_FRAMES - queued_frames) / TWINKLE_AUDIO_MAX_FRAMES;
}

#endif /* TWINKLE_PACING_H */
