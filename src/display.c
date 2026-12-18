#include "twink/display.h"
#include "twink/gpu.h"
#include "twink/movie.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct TwinkDisplay {
    SDL_Renderer *renderer;
    SDL_Texture *screen;
    TwinkMovie *movie;
    unsigned video_program;
    int video_age;
    int video_ready;
    uint32_t pixels[TWINK_SCREEN_W * TWINK_SCREEN_H];
};

TwinkDisplay *twink_display_create(SDL_Renderer *renderer,
                                   const char *video_dir,
                                   const char *video_prefix) {
    if (!renderer) return NULL;
    TwinkDisplay *d = (TwinkDisplay *)calloc(1, sizeof(*d));
    if (!d) return NULL;
    d->renderer = renderer;
    d->screen = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                  SDL_TEXTUREACCESS_STREAMING,
                                  TWINK_SCREEN_W, TWINK_SCREEN_H);
    if (!d->screen) {
        free(d);
        return NULL;
    }
    SDL_SetTextureScaleMode(d->screen, SDL_SCALEMODE_NEAREST);
    SDL_SetTextureBlendMode(d->screen, SDL_BLENDMODE_NONE);

    if (video_dir && video_prefix) {
        if (!twink_movie_supported()) {
            fprintf(stderr, "Video disabled: rebuild libtwink with FFmpeg development libraries.\n");
        } else {
            d->movie = twink_movie_create(video_dir, video_prefix);
        }
    }
    return d;
}

void twink_display_destroy(TwinkDisplay *d) {
    if (!d) return;
    twink_movie_destroy(d->movie);
    if (d->screen) SDL_DestroyTexture(d->screen);
    free(d);
}

static int draw_video(TwinkDisplay *d, unsigned program, int age, uint32_t *pixels) {
    if (!d->movie) return 0;
    if (program != d->video_program || (program && age < d->video_age)) {
        twink_movie_close(d->movie);
        d->video_program = program;
        d->video_ready = program && twink_movie_open(d->movie, program);
        if (program && !d->video_ready) {
            fprintf(stderr, "Cannot play VCD program %u\n", program);
        }
    }
    d->video_age = age;
    if (!d->video_ready) return 0;
    if (twink_movie_draw(d->movie, age, pixels)) return 1;
    fprintf(stderr, "Cannot decode VCD program %u at tick %d\n", d->video_program, age);
    twink_movie_close(d->movie);
    d->video_ready = 0;
    return 0;
}

int twink_display_draw(TwinkDisplay *d,
                       unsigned video_program,
                       int video_age,
                       const unsigned char marquee_leds[TWINK_MARQUEE_COLUMNS],
                       bool show_marquee,
                       TwinkRenderCallback render_cb,
                       void *userdata,
                       uint32_t *pixels_out) {
    if (!d || !d->screen) return 0;
    uint32_t *buf = pixels_out ? pixels_out : d->pixels;
    int has_video = draw_video(d, video_program, video_age, buf);
    if (render_cb) {
        render_cb(userdata, buf, has_video);
    } else if (!has_video) {
        memset(buf, 0, TWINK_SCREEN_W * TWINK_SCREEN_H * sizeof(uint32_t));
    }

    SDL_SetRenderDrawColor(d->renderer, 0, 0, 0, 255);
    SDL_RenderClear(d->renderer);
    if (!SDL_UpdateTexture(d->screen, NULL, buf, TWINK_SCREEN_W * (int)sizeof(uint32_t))) {
        return 0;
    }
    SDL_FRect dst = { 0.0f, 0.0f, (float)TWINK_DISPLAY_WIDTH, (float)TWINK_DISPLAY_GAME_HEIGHT };
    if (!SDL_RenderTexture(d->renderer, d->screen, NULL, &dst)) {
        return 0;
    }
    if (show_marquee && marquee_leds) {
        return twink_draw_marquee_segments(d->renderer, marquee_leds, TWINK_DISPLAY_GAME_HEIGHT) ? 1 : 0;
    }
    return 1;
}
