#include "twinkle/desktop.h"
#include "twinkle/gpu.h"
#include "twinkle/keyboard.h"
#include "twinkle/pacing.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL3/SDL.h>

typedef struct {
    int prev_state;
    int prev_sub;
    unsigned prev_video;
    int age;
    int index;
} CaptureTracker;

static void maybe_capture_frame(CaptureTracker *tr, const char *frames_dir,
                                const TwinkleFrame *frame, const uint32_t *pixels) {
    if (!frames_dir || !pixels) return;
    if (frame->capture_state != tr->prev_state ||
        frame->capture_substate != tr->prev_sub ||
        frame->video_program != tr->prev_video) {
        tr->prev_state = frame->capture_state;
        tr->prev_sub = frame->capture_substate;
        tr->prev_video = frame->video_program;
        tr->age = 0;
    }
    /* Retail intro MPEGs open on ~2 seconds of black. */
    if (++tr->age != (frame->video_program ? 180 : 30)) return;
    char path[4096];
    if (snprintf(path, sizeof(path), "%s/%04d-state-%d-sub-%d.bmp",
                 frames_dir, tr->index++, frame->capture_state,
                 frame->capture_substate) < (int)sizeof(path)) {
        twinkle_gpu_save_bmp(path, pixels);
    }
}

static int parse_args(int argc, char **argv, TwinkleDesktopOptions *opts) {
    memset(opts, 0, sizeof(*opts));
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--show-device-check") == 0) {
            opts->show_device_check = 1;
        } else if (strcmp(argv[i], "--marquee") == 0) {
            opts->show_marquee = true;
        } else if (strcmp(argv[i], "--float") == 0) {
            opts->float_window = true;
        } else if (strcmp(argv[i], "--unlock-all") == 0) {
            opts->unlock_all = 1;
        } else if (strcmp(argv[i], "--autoplay") == 0 ||
                   strcmp(argv[i], "--perfect-great") == 0) {
            opts->autoplay = 1;
        } else if (strcmp(argv[i], "--song-select-timeout") == 0) {
            char *end = NULL;
            const char *value = (i + 1 < argc) ? argv[++i] : "";
            long seconds = strtol(value, &end, 10);
            if (seconds < 1 || seconds > 3600 || (end && *end)) {
                fprintf(stderr, "--song-select-timeout expects 1 to 3600 seconds\n");
                return 0;
            }
            opts->song_select_timeout = (int)seconds;
        } else if (strcmp(argv[i], "--program") == 0 && i + 1 < argc) {
            opts->program_dir = argv[++i];
        } else if (strcmp(argv[i], "--exe") == 0 && i + 1 < argc) {
            opts->exe_path = argv[++i];
        } else if (strcmp(argv[i], "--sound-hdd") == 0 && i + 1 < argc) {
            opts->sound_hdd = argv[++i];
        } else if (strcmp(argv[i], "--video-dir") == 0 && i + 1 < argc) {
            opts->video_dir = argv[++i];
        } else if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            opts->frames_dir = argv[++i];
        } else {
            fprintf(stderr, "Unknown or incomplete option: %s\n", argv[i]);
            return 0;
        }
    }
    return 1;
}

int twinkle_desktop_run(const TwinkleDesktopApp *app, int argc, char **argv) {
    if (!app || !app->step) return 2;

    TwinkleDesktopOptions opts;
    if (!parse_args(argc, argv, &opts)) return 2;

    if (app->init && !app->init(app->userdata, &opts)) {
        return 1;
    }

    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "512");
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        if (app->shutdown) app->shutdown(app->userdata);
        return 1;
    }

    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;
    TwinkleDisplay *display = NULL;
    int height = opts.show_marquee ? TWINKLE_DISPLAY_HEIGHT : TWINKLE_DISPLAY_GAME_HEIGHT;
    const char *title = app->window_title ? app->window_title : "Bemani Twinklele";

    SDL_WindowFlags win_flags = SDL_WINDOW_RESIZABLE |
        (opts.float_window ? SDL_WINDOW_ALWAYS_ON_TOP : 0);
    if (!SDL_CreateWindowAndRenderer(title, TWINKLE_DISPLAY_WIDTH, height,
                                     win_flags, &window, &renderer) ||
        !SDL_SetRenderLogicalPresentation(renderer, TWINKLE_DISPLAY_WIDTH, height,
                                          SDL_LOGICAL_PRESENTATION_LETTERBOX) ||
        !(display = twinkle_display_create(renderer, opts.video_dir, app->video_prefix))) {
        fprintf(stderr, "SDL window/display setup failed: %s\n", SDL_GetError());
        twinkle_display_destroy(display);
        if (renderer) SDL_DestroyRenderer(renderer);
        if (window) SDL_DestroyWindow(window);
        SDL_Quit();
        if (app->shutdown) app->shutdown(app->userdata);
        return 1;
    }

    const SDL_AudioSpec spec = { SDL_AUDIO_F32, 2, TWINKLE_AUDIO_RATE };
    SDL_AudioStream *audio = SDL_OpenAudioDeviceStream(
        SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, NULL, NULL);
    if (!audio || !SDL_ResumeAudioStreamDevice(audio)) {
        fprintf(stderr, "Audio unavailable; using timer pacing: %s\n", SDL_GetError());
        if (audio) SDL_DestroyAudioStream(audio);
        audio = NULL;
    }

    uint32_t *pixels = (uint32_t *)calloc(TWINKLE_SCREEN_W * TWINKLE_SCREEN_H, sizeof(uint32_t));
    float stereo[2 * TWINKLE_AUDIO_MAX_FRAMES];
    const int tick_audio_bytes = (int)sizeof(stereo);
    uint32_t held = 0;
    int muted = 0;
    uint64_t deadline = 0;
    int running = pixels != NULL;
    int result = pixels ? 0 : 1;
    CaptureTracker capture = { -1, -1, 0, 0, 0 };

    while (running) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) {
                running = 0;
            } else if (ev.type == SDL_EVENT_KEY_DOWN || ev.type == SDL_EVENT_KEY_UP) {
                if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat) {
                    if (ev.key.scancode == SDL_SCANCODE_ESCAPE) running = 0;
                    if (ev.key.scancode == SDL_SCANCODE_4 && audio) {
                        muted = !muted;
                        SDL_SetAudioStreamGain(audio, muted ? 0.0f : 1.0f);
                    }
                }
                uint32_t bit = twinkle_cabinet_key(ev.key.scancode);
                if (bit) {
                    if (ev.type == SDL_EVENT_KEY_DOWN) held |= bit;
                    else held &= ~bit;
                }
            }
        }
        if (!running) break;

        if (audio) {
            int queued = SDL_GetAudioStreamQueued(audio);
            if (queued < 0) {
                fprintf(stderr, "Audio queue query failed: %s\n", SDL_GetError());
                result = 1;
                break;
            }
            if (queued >= tick_audio_bytes) {
                SDL_Delay(1);
                continue;
            }
        }

        TwinkleFrame frame;
        memset(&frame, 0, sizeof(frame));
        app->step(app->userdata, held, &frame);

        if (app->audio_tick) {
            int samples = app->audio_tick(app->userdata, &frame, stereo);
            if (audio && samples > 0 &&
                !SDL_PutAudioStreamData(audio, stereo, samples * 2 * (int)sizeof(float))) {
                fprintf(stderr, "Audio queue write failed: %s\n", SDL_GetError());
                result = 1;
                break;
            }
        }

        if (!twinkle_display_draw(display, frame.video_program, frame.video_age,
                                frame.marquee_leds, opts.show_marquee,
                                app->render, app->userdata, pixels)) {
            fprintf(stderr, "Display error: %s\n", SDL_GetError());
            result = 1;
            break;
        }
        maybe_capture_frame(&capture, opts.frames_dir, &frame, pixels);

        uint64_t now = SDL_GetTicksNS();
        if (now < deadline) SDL_DelayPrecise(deadline - now);
        deadline = twinkle_next_deadline(deadline, now);
        if (!SDL_RenderPresent(renderer)) {
            fprintf(stderr, "Present error: %s\n", SDL_GetError());
            result = 1;
            break;
        }
    }

    free(pixels);
    if (audio) SDL_DestroyAudioStream(audio);
    twinkle_display_destroy(display);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    if (app->shutdown) app->shutdown(app->userdata);
    return result;
}
