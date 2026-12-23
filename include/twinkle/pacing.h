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

/* Smoothed wall-clock estimate of when the latest game tick began, used to
 * draw moving sprites between ticks while audio keeps pacing the game. */
typedef struct TwinkleTickClock {
    uint64_t base_ns;
    int valid;
} TwinkleTickClock;

static inline void twinkle_tick_clock_step(TwinkleTickClock *clock, uint64_t now) {
    if (!clock->valid) {
        clock->base_ns = now;
        clock->valid = 1;
        return;
    }
    uint64_t predicted = clock->base_ns + TWINKLE_TICK_NS;
    int64_t error = (int64_t)(now - predicted);
    if (error > 4 * (int64_t)TWINKLE_TICK_NS || error < -4 * (int64_t)TWINKLE_TICK_NS) {
        clock->base_ns = now;
    } else {
        clock->base_ns = predicted + (uint64_t)(error / 16);
    }
}

/* 16.16 ticks elapsed since the latest tick, clamped to -1.0..1.0. */
static inline int twinkle_tick_clock_phase(const TwinkleTickClock *clock, uint64_t now) {
    if (!clock->valid) return 0;
    int64_t phase = (int64_t)(now - clock->base_ns) * 65536 / (int64_t)TWINKLE_TICK_NS;
    if (phase < -65536) phase = -65536;
    if (phase > 65536) phase = 65536;
    return (int)phase;
}

#endif /* TWINKLE_PACING_H */
