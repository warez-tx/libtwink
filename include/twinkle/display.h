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

typedef enum TwinkleLayer {
    TWINKLE_LAYER_BACK = 0,
    TWINKLE_LAYER_FRONT = 1
} TwinkleLayer;

/* Layered render callback for a 640x(240*scale_y) framebuffer. BACK is drawn
 * once per game tick over the scaled video (clear it when has_video is 0).
 * FRONT is drawn over a copy of BACK for every presented frame, with phase as
 * the 16.16 fraction of a tick elapsed since the latest step. */
typedef void (*TwinkleLayerCallback)(void *userdata, uint32_t *pixels, int scale_y,
                                     int phase, TwinkleLayer layer, int has_video);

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

/* Prepare the per-tick back layer after each game step. */
int twinkle_display_prepare_layers(TwinkleDisplay *disp,
                                   unsigned video_program,
                                   int video_age,
                                   int scale_y,
                                   TwinkleLayerCallback layer_cb,
                                   void *userdata);

/* Compose the front layer over the prepared back layer and draw it. */
int twinkle_display_present_layers(TwinkleDisplay *disp,
                                   int phase,
                                   const unsigned char marquee_leds[TWINKLE_MARQUEE_COLUMNS],
                                   bool show_marquee,
                                   TwinkleLayerCallback layer_cb,
                                   void *userdata);

#ifdef __cplusplus
}
#endif

#endif /* TWINKLE_DISPLAY_H */
