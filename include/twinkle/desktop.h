#ifndef TWINKLE_DESKTOP_H
#define TWINKLE_DESKTOP_H

#include <stdbool.h>
#include <stdint.h>

#include "twinkle/cli.h"
#include "twinkle/debug.h"
#include "twinkle/display.h"
#include "twinkle/io.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Per-frame output returned by the game's step callback. */
typedef struct TwinkleFrame {
    unsigned video_program;
    int video_age;
    unsigned char marquee_leds[TWINKLE_MARQUEE_COLUMNS];
    int capture_state;
    int capture_substate;
} TwinkleFrame;

/* Game-specific callbacks wired into the shared SDL3 + FFmpeg desktop shell. */
typedef struct TwinkleDesktopApp {
    const char *window_title;
    const char *video_prefix; /* e.g. "gc992-jaa04", "gc985-jaa04", "gq863-jaa04" */
    void *userdata;
    int (*init)(void *userdata, const TwinkleDesktopOptions *opts);
    void (*step)(void *userdata, uint32_t held_keys, TwinkleFrame *frame_out);
    TwinkleRenderCallback render;
    int (*audio_tick)(void *userdata, const TwinkleFrame *frame, float *stereo_out);
    void (*shutdown)(void *userdata);
    /* Optional layered renderer for --smooth-notes and --render-scale. */
    TwinkleLayerCallback render_layer;
    /* Optional, read only on the desktop thread while --debug is open. */
    const TwinkleDebugField *debug_root;
    const void *debug_state;
} TwinkleDesktopApp;

/* Parse standard Twinkle CLI flags, open SDL3 window/audio/display, run the
 * NTSC 59.8261 Hz audio-paced loop, and tear down cleanly. Returns process exit code. */
int twinkle_desktop_run(const TwinkleDesktopApp *app, int argc, char **argv);

#ifdef __cplusplus
}
#endif

#endif /* TWINKLE_DESKTOP_H */
