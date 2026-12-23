#include "twinkle/display.h"
#include "twinkle/gpu.h"
#include "twinkle/movie.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct TwinkleDisplay {
    SDL_Renderer *renderer;
    SDL_Texture *screen;
    TwinkleMovie *movie;
    unsigned video_program;
    int video_age;
    int video_ready;
    uint32_t pixels[TWINKLE_SCREEN_W * TWINKLE_SCREEN_H];
    SDL_Texture *layered;
    uint32_t *back;
    uint32_t *front;
    int layer_scale;
    int layer_has_video;
};

TwinkleDisplay *twinkle_display_create(SDL_Renderer *renderer,
                                   const char *video_dir,
                                   const char *video_prefix) {
    if (!renderer) return NULL;
    TwinkleDisplay *d = (TwinkleDisplay *)calloc(1, sizeof(*d));
    if (!d) return NULL;
    d->renderer = renderer;
    d->screen = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                  SDL_TEXTUREACCESS_STREAMING,
                                  TWINKLE_SCREEN_W, TWINKLE_SCREEN_H);
    if (!d->screen) {
        free(d);
        return NULL;
    }
    SDL_SetTextureScaleMode(d->screen, SDL_SCALEMODE_NEAREST);
    SDL_SetTextureBlendMode(d->screen, SDL_BLENDMODE_NONE);

    if (video_dir && video_prefix) {
        if (!twinkle_movie_supported()) {
            fprintf(stderr, "Video disabled: rebuild libtwink with FFmpeg development libraries.\n");
        } else {
            d->movie = twinkle_movie_create(video_dir, video_prefix);
        }
    }
    return d;
}

void twinkle_display_destroy(TwinkleDisplay *d) {
    if (!d) return;
    twinkle_movie_destroy(d->movie);
    if (d->layered) SDL_DestroyTexture(d->layered);
    free(d->back);
    free(d->front);
    if (d->screen) SDL_DestroyTexture(d->screen);
    free(d);
}

static int draw_video(TwinkleDisplay *d, unsigned program, int age, uint32_t *pixels) {
    if (!d->movie) return 0;
    if (program != d->video_program || (program && age < d->video_age)) {
        twinkle_movie_close(d->movie);
        d->video_program = program;
        d->video_ready = program && twinkle_movie_open(d->movie, program);
        if (program && !d->video_ready) {
            fprintf(stderr, "Cannot play VCD program %u\n", program);
        }
    }
    d->video_age = age;
    if (!d->video_ready) return 0;
    if (twinkle_movie_draw(d->movie, age, pixels)) return 1;
    fprintf(stderr, "Cannot decode VCD program %u at tick %d\n", d->video_program, age);
    twinkle_movie_close(d->movie);
    d->video_ready = 0;
    return 0;
}

int twinkle_display_draw(TwinkleDisplay *d,
                       unsigned video_program,
                       int video_age,
                       const unsigned char marquee_leds[TWINKLE_MARQUEE_COLUMNS],
                       bool show_marquee,
                       TwinkleRenderCallback render_cb,
                       void *userdata,
                       uint32_t *pixels_out) {
    if (!d || !d->screen) return 0;
    uint32_t *buf = pixels_out ? pixels_out : d->pixels;
    int has_video = draw_video(d, video_program, video_age, buf);
    if (render_cb) {
        render_cb(userdata, buf, has_video);
    } else if (!has_video) {
        memset(buf, 0, TWINKLE_SCREEN_W * TWINKLE_SCREEN_H * sizeof(uint32_t));
    }

    SDL_SetRenderDrawColor(d->renderer, 0, 0, 0, 255);
    SDL_RenderClear(d->renderer);
    if (!SDL_UpdateTexture(d->screen, NULL, buf, TWINKLE_SCREEN_W * (int)sizeof(uint32_t))) {
        return 0;
    }
    SDL_FRect dst = { 0.0f, 0.0f, (float)TWINKLE_DISPLAY_WIDTH, (float)TWINKLE_DISPLAY_GAME_HEIGHT };
    if (!SDL_RenderTexture(d->renderer, d->screen, NULL, &dst)) {
        return 0;
    }
    if (show_marquee && marquee_leds) {
        return twinkle_draw_marquee_segments(d->renderer, marquee_leds, TWINKLE_DISPLAY_GAME_HEIGHT) ? 1 : 0;
    }
    return 1;
}

static int ensure_layers(TwinkleDisplay *d, int scale) {
    if (scale < 1) scale = 1;
    if (scale > TWINKLE_GPU_MAX_SCALE) scale = TWINKLE_GPU_MAX_SCALE;
    if (d->layered && d->layer_scale == scale) return scale;
    if (d->layered) SDL_DestroyTexture(d->layered);
    free(d->back);
    free(d->front);
    size_t count = (size_t)TWINKLE_SCREEN_W * TWINKLE_SCREEN_H * (size_t)scale;
    d->back = (uint32_t *)calloc(count, sizeof(uint32_t));
    d->front = (uint32_t *)calloc(count, sizeof(uint32_t));
    d->layered = SDL_CreateTexture(d->renderer, SDL_PIXELFORMAT_ARGB8888,
                                   SDL_TEXTUREACCESS_STREAMING,
                                   TWINKLE_SCREEN_W, TWINKLE_SCREEN_H * scale);
    if (!d->back || !d->front || !d->layered) {
        d->layer_scale = 0;
        return 0;
    }
    SDL_SetTextureScaleMode(d->layered, SDL_SCALEMODE_NEAREST);
    SDL_SetTextureBlendMode(d->layered, SDL_BLENDMODE_NONE);
    d->layer_scale = scale;
    return scale;
}

int twinkle_display_prepare_layers(TwinkleDisplay *d,
                                   unsigned video_program,
                                   int video_age,
                                   int scale_y,
                                   TwinkleLayerCallback layer_cb,
                                   void *userdata) {
    if (!d || !layer_cb) return 0;
    int scale = ensure_layers(d, scale_y);
    if (!scale) return 0;
    int has_video = draw_video(d, video_program, video_age, d->pixels);
    if (has_video) {
        for (int y = 0; y < TWINKLE_SCREEN_H; y++) {
            const uint32_t *src = &d->pixels[y * TWINKLE_SCREEN_W];
            for (int k = 0; k < scale; k++) {
                memcpy(&d->back[(y * scale + k) * TWINKLE_SCREEN_W], src,
                       TWINKLE_SCREEN_W * sizeof(uint32_t));
            }
        }
    }
    d->layer_has_video = has_video;
    layer_cb(userdata, d->back, scale, 0, TWINKLE_LAYER_BACK, has_video);
    return 1;
}

int twinkle_display_present_layers(TwinkleDisplay *d,
                                   int phase,
                                   const unsigned char marquee_leds[TWINKLE_MARQUEE_COLUMNS],
                                   bool show_marquee,
                                   TwinkleLayerCallback layer_cb,
                                   void *userdata) {
    if (!d || !layer_cb || !d->layer_scale) return 0;
    int scale = d->layer_scale;
    size_t count = (size_t)TWINKLE_SCREEN_W * TWINKLE_SCREEN_H * (size_t)scale;
    memcpy(d->front, d->back, count * sizeof(uint32_t));
    layer_cb(userdata, d->front, scale, phase, TWINKLE_LAYER_FRONT, d->layer_has_video);

    SDL_SetRenderDrawColor(d->renderer, 0, 0, 0, 255);
    SDL_RenderClear(d->renderer);
    if (!SDL_UpdateTexture(d->layered, NULL, d->front, TWINKLE_SCREEN_W * (int)sizeof(uint32_t))) {
        return 0;
    }
    SDL_FRect dst = { 0.0f, 0.0f, (float)TWINKLE_DISPLAY_WIDTH, (float)TWINKLE_DISPLAY_GAME_HEIGHT };
    if (!SDL_RenderTexture(d->renderer, d->layered, NULL, &dst)) {
        return 0;
    }
    if (show_marquee && marquee_leds) {
        return twinkle_draw_marquee_segments(d->renderer, marquee_leds, TWINKLE_DISPLAY_GAME_HEIGHT) ? 1 : 0;
    }
    return 1;
}
