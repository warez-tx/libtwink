#ifndef TWINKLE_DESKTOP_H
#define TWINKLE_DESKTOP_H

#include <stdbool.h>
#include <stdint.h>

#include "twinkle/display.h"
#include "twinkle/io.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Standard CLI options parsed by twinkle_desktop_run(). */
typedef struct TwinkleDesktopOptions {
    int show_device_check;
    bool show_marquee;
    bool float_window;
    int unlock_all;
    int autoplay;
    int song_select_timeout;
    const char *program_dir;
    const char *exe_path;
    const char *sound_hdd;
    const char *video_dir;
    const char *frames_dir;
} TwinkleDesktopOptions;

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
} TwinkleDesktopApp;

/* Parse standard Twinklele CLI flags, open SDL3 window/audio/display, run the
 * NTSC 59.8261 Hz audio-paced loop, and tear down cleanly. Returns process exit code. */
int twinkle_desktop_run(const TwinkleDesktopApp *app, int argc, char **argv);

#ifdef __cplusplus
}
#endif

#endif /* TWINKLE_DESKTOP_H */
