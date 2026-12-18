#ifndef TWINKLE_DISPLAY_H
#define TWINKLE_DISPLAY_H

#include <stdbool.h>
#include <stdint.h>
#include <SDL3/SDL.h>

#include "twinkle/io.h"
#include "twinkle/segments.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct TwinkleDisplay TwinkleDisplay;

/* Callback that composites the game's 640x240 ARGB8888 PSX framebuffer.
 * When `has_video` is non-zero, `pixels` already holds the decoded MPEG-1
 * video frame so the game should draw non-black pixels over it; otherwise the
 * game should clear/fill the entire buffer. */
typedef void (*TwinkleRenderCallback)(void *userdata, uint32_t *pixels, int has_video);

TwinkleDisplay *twinkle_display_create(SDL_Renderer *renderer,
                                   const char *video_dir,
                                   const char *video_prefix);
void twinkle_display_destroy(TwinkleDisplay *disp);

/* Draw one frame: optional MPEG-1 video + PSX framebuffer + optional 9-column
 * 14-segment LED marquee bar. If `pixels_out` is non-NULL, the final 640x240
 * ARGB8888 framebuffer is written there (e.g. for BMP capture). */
int twinkle_display_draw(TwinkleDisplay *disp,
                       unsigned video_program,
                       int video_age,
                       const unsigned char marquee_leds[TWINKLE_MARQUEE_COLUMNS],
                       bool show_marquee,
                       TwinkleRenderCallback render_cb,
                       void *userdata,
                       uint32_t *pixels_out);

#ifdef __cplusplus
}
#endif

#endif /* TWINKLE_DISPLAY_H */
