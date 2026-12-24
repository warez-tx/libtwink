#undef NDEBUG
#include <assert.h>
#include "twinkle/audio.h"
#include "twinkle/desktop.h"
#include "../src/inspector.h"

static signed char data[65536];
static const char *label(const void *root, int64_t value) {
    return *(const signed char *)root == 1 && value == -42 ? "SAMPLE" : NULL;
}

static const TwinkleDebugField element = {NULL, "signed char", 0, 1, TWINKLE_DEBUG_SIGNED, 0, NULL, label};
static const TwinkleDebugField array = {"data", "signed char[]", 0, sizeof data,
                                        TWINKLE_DEBUG_ARRAY, sizeof data, &element, NULL};
static const TwinkleDebugField root = {"g", "State", 0, sizeof data, TWINKLE_DEBUG_STRUCT, 1, &array, NULL};

static void test_range_and_snapshot(void) {
    assert(SDL_Init(SDL_INIT_VIDEO));
    SDL_Window *game = SDL_CreateWindow("game", 640, 480, 0);
    Inspector view = {0};
    assert(game && inspector_open(&view, &root, data, game));
    assert(inspector_font(&view.font, view.renderer, 2));
    assert(view.font.glyph['A'].h == 40);
    inspector_draw(&view);
    SDL_Event move = {.key = {.type = SDL_EVENT_KEY_DOWN, .scancode = SDL_SCANCODE_DOWN}};
    inspector_event(&view, &move);
    assert(view.selected == 1);
    assert(view.count == 2);
    SDL_Event click = {.button = {.type = SDL_EVENT_MOUSE_BUTTON_DOWN, .button = SDL_BUTTON_LEFT,
                                  .x = 40, .y = INSPECTOR_TOP + INSPECTOR_LINE + 5}};
    inspector_event(&view, &click);
    assert(view.rows[1].open);
    for (int i = 0; i < 2; ++i) inspector_toggle(&view, view.count - 1);
    assert(view.count == 2 + 16 + 64 + 64);
    InspectorRow *last = &view.rows[view.count - 1];
    assert(last->offset == sizeof data - 1);
    data[last->offset] = -42;
    data[0] = 1;
    int width;
    inspector_page(&view, &width);
    click.button.x = width - 60;
    click.button.y = 28;
    inspector_event(&view, &click);
    assert(view.snapshot);
    data[0] = 0;
    char text[32];
    inspector_value(last, view.snapshot, 100, text, sizeof text);
    assert(!strcmp(text, "SAMPLE (-42)"));
    inspector_value(last, view.snapshot, 101, text, 8);
    assert(!strcmp(text, "-42"));
    inspector_value(last, view.state, 102, text, sizeof text);
    assert(!strcmp(text, "-42") && !last->changed_until);
    data[last->offset] = 23;
    inspector_event(&view, &click);
    assert(!view.snapshot);
    inspector_value(last, view.state, 200, text, sizeof text);
    assert(!strcmp(text, "23") && last->changed_until > 200);
    inspector_toggle(&view, 1);
    assert(view.count == 2);
    inspector_close(&view);
    SDL_DestroyWindow(game);
    SDL_Quit();
}

typedef struct TestRun {
    int ticks;
    bool debug;
    SDL_WindowID game, inspector;
} TestRun;

static void key(SDL_WindowID id, SDL_Scancode code) {
    SDL_Event event = {.key = {.type = SDL_EVENT_KEY_DOWN, .windowID = id, .scancode = code}};
    assert(SDL_PushEvent(&event));
}

static void step(void *userdata, uint32_t keys, TwinkleFrame *frame) {
    (void)frame;
    TestRun *run = userdata;
    int count;
    SDL_Window **windows = SDL_GetWindows(&count);
    assert(windows);
    switch (run->ticks++) {
    case 0:
        assert(count == 1 + run->debug);
        for (int i = 0; i < count; ++i) {
            if (!strcmp(SDL_GetWindowTitle(windows[i]), "game"))
                run->game = SDL_GetWindowID(windows[i]);
            else run->inspector = SDL_GetWindowID(windows[i]);
        }
        assert(run->game);
        if (run->debug) {
            assert(run->inspector);
            key(run->inspector, SDL_SCANCODE_RIGHT);
            key(run->inspector, SDL_SCANCODE_3);
        }
        break;
    case 1:
        assert(!keys);
        if (run->debug) {
            SDL_Event close = {.window = {.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED,
                                         .windowID = run->inspector}};
            assert(SDL_PushEvent(&close));
        }
        key(run->game, SDL_SCANCODE_3);
        break;
    case 2:
        assert(count == 1 && keys == TWINKLE_CREDIT);
        key(run->game, SDL_SCANCODE_ESCAPE);
        break;
    default: assert(0);
    }
    SDL_free(windows);
}

static void render(void *userdata, uint32_t *pixels, int video) {
    (void)userdata; (void)pixels; (void)video;
}

static int audio(void *userdata, const TwinkleFrame *frame, float *stereo) {
    (void)userdata; (void)frame;
    memset(stereo, 0, 2 * TWINKLE_AUDIO_MAX_FRAMES * sizeof *stereo);
    return TWINKLE_AUDIO_MAX_FRAMES;
}

static void layer(void *userdata, uint32_t *pixels, int scale, int phase, TwinkleLayer which, int video) {
    (void)scale; (void)phase; (void)which;
    render(userdata, pixels, video);
}

int main(void) {
    test_range_and_snapshot();
    char *args[] = {"test", "--marquee", "--debug", "--smooth-notes"};
    for (int argc = 2; argc <= 4; ++argc) {
        TestRun run = {.debug = argc >= 3};
        TwinkleDesktopApp app = {
            .window_title = "game", .step = step, .render = render, .render_layer = layer,
            .debug_root = &root, .debug_state = data, .userdata = &run, .audio_tick = audio
        };
        assert(twinkle_desktop_run(&app, argc, args) == 0 && run.ticks == 3);
    }
    puts("test_inspector: ok");
}
