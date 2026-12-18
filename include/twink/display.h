#ifndef TWINK_DISPLAY_H
#define TWINK_DISPLAY_H

#include <stdbool.h>
#include <stdint.h>
#include <SDL3/SDL.h>

#include "twink/io.h"
#include "twink/segments.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct TwinkDisplay TwinkDisplay;

/* Callback that composites the game's 640x240 ARGB8888 PSX framebuffer.
 * When `has_video` is non-zero, `pixels` already holds the decoded MPEG-1
 * video frame so the game should draw non-black pixels over it; otherwise the
 * game should clear/fill the entire buffer. */
typedef void (*TwinkRenderCallback)(void *userdata, uint32_t *pixels, int has_video);

TwinkDisplay *twink_display_create(SDL_Renderer *renderer,
                                   const char *video_dir,
                                   const char *video_prefix);
void twink_display_destroy(TwinkDisplay *disp);

/* Draw one frame: optional MPEG-1 video + PSX framebuffer + optional 9-column
 * 14-segment LED marquee bar. If `pixels_out` is non-NULL, the final 640x240
 * ARGB8888 framebuffer is written there (e.g. for BMP capture). */
int twink_display_draw(TwinkDisplay *disp,
                       unsigned video_program,
                       int video_age,
                       const unsigned char marquee_leds[TWINK_MARQUEE_COLUMNS],
                       bool show_marquee,
                       TwinkRenderCallback render_cb,
                       void *userdata,
                       uint32_t *pixels_out);

#ifdef __cplusplus
}
#endif

#endif /* TWINK_DISPLAY_H */
