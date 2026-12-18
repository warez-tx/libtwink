#ifndef TWINK_DESKTOP_H
#define TWINK_DESKTOP_H

#include <stdbool.h>
#include <stdint.h>

#include "twink/display.h"
#include "twink/io.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Standard CLI options parsed by twink_desktop_run(). */
typedef struct TwinkDesktopOptions {
    int show_device_check;
    bool show_marquee;
    int unlock_all;
    int autoplay;
    int song_select_timeout;
    const char *program_dir;
    const char *exe_path;
    const char *sound_hdd;
    const char *video_dir;
    const char *frames_dir;
} TwinkDesktopOptions;

/* Per-frame output returned by the game's step callback. */
typedef struct TwinkFrame {
    unsigned video_program;
    int video_age;
    unsigned char marquee_leds[TWINK_MARQUEE_COLUMNS];
    int capture_state;
    int capture_substate;
} TwinkFrame;

/* Game-specific callbacks wired into the shared SDL3 + FFmpeg desktop shell. */
typedef struct TwinkDesktopApp {
    const char *window_title;
    const char *video_prefix; /* e.g. "gc992-jaa04", "gc985-jaa04", "gq863-jaa04" */
    void *userdata;
    int (*init)(void *userdata, const TwinkDesktopOptions *opts);
    void (*step)(void *userdata, uint32_t held_keys, TwinkFrame *frame_out);
    TwinkRenderCallback render;
    int (*audio_tick)(void *userdata, const TwinkFrame *frame, float *stereo_out);
    void (*shutdown)(void *userdata);
} TwinkDesktopApp;

/* Parse standard Twinkle CLI flags, open SDL3 window/audio/display, run the
 * NTSC 59.8261 Hz audio-paced loop, and tear down cleanly. Returns process exit code. */
int twink_desktop_run(const TwinkDesktopApp *app, int argc, char **argv);

#ifdef __cplusplus
}
#endif

#endif /* TWINK_DESKTOP_H */
