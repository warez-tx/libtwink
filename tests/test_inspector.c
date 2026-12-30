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

static void test_character_values(void) {
    const TwinkleDebugField character = {NULL, "char", 0, 1, TWINKLE_DEBUG_SIGNED, 0, NULL, NULL};
    const TwinkleDebugField bytes = {NULL, "unsigned char", 0, 1, TWINKLE_DEBUG_UNSIGNED, 0, NULL, NULL};
    const TwinkleDebugField string = {"text", "char[]", 0, 4, TWINKLE_DEBUG_ARRAY, 4, &character, NULL};
    const TwinkleDebugField blob = {"bytes", "unsigned char[]", 0, 4, TWINKLE_DEBUG_ARRAY, 4, &bytes, NULL};
    const unsigned char input[] = {'A', '\n', '"', 'B', 'X', '\0', 0xff};
    char text[32];
    InspectorRow row = {.field = &character};
    inspector_value(&row, input, 10, text, sizeof text);
    assert(!strcmp(text, "'A'"));
    row.offset = 1;
    inspector_value(&row, input, 20, text, sizeof text);
    assert(!strcmp(text, "'\\n'") && row.changed_until > 20);
    row.offset = 6;
    inspector_value(&row, input, 30, text, sizeof text);
    assert(!strcmp(text, "'\\xFF'"));
    row = (InspectorRow){.field = &string};
    inspector_value(&row, input, 40, text, sizeof text);
    assert(!strcmp(text, "\"A\\n\\\"B\""));
    inspector_value(&row, input, 40, text, 7);
    assert(!strcmp(text, "\"A...\""));
    row.offset = 3;
    inspector_value(&row, input, 40, text, sizeof text);
    assert(!strcmp(text, "\"BX\\0\\xFF\""));
    const unsigned char padded[] = {0, 'O', 'K', 0, 'X'};
    row.offset = 0;
    inspector_value(&row, padded, 40, text, sizeof text);
    assert(!strcmp(text, "\"OK\""));
    const unsigned char empty[4] = {0};
    inspector_value(&row, empty, 40, text, sizeof text);
    assert(!strcmp(text, "\"\""));
    row = (InspectorRow){.field = &bytes};
    inspector_value(&row, input, 50, text, sizeof text);
    assert(!strcmp(text, "65"));
    row.field = &blob;
    inspector_value(&row, input, 50, text, sizeof text);
    assert(!strcmp(text, "[4]"));
}

static void test_narrow_labels(void) {
    char text[32];
    inspector_labeled_value(text, sizeof text, "DOUBLE_PLAY_DISABLED", 0);
    assert(!strcmp(text, "DOUBLE_PLAY_DISABLED (0)"));
    inspector_labeled_value(text, 20, "DOUBLE_PLAY_DISABLED", 0);
    assert(!strcmp(text, "DOUBLE_PLAY_... (0)"));
    inspector_labeled_value(text, 20, "DOUBLE_PLAY_ENABLED", 2);
    assert(!strcmp(text, "DOUBLE_PLAY_... (2)"));
    inspector_labeled_value(text, 9, "DOUBLE_PLAY_DISABLED", 0);
    assert(!strcmp(text, "D... (0)"));
    inspector_labeled_value(text, 5, "DOUBLE_PLAY_DISABLED", 0);
    assert(!strcmp(text, "D..."));
}

static void test_column_resize(Inspector *view) {
    assert(SDL_SetWindowSize(view->window, 520, 400));
    int width;
    inspector_page(view, &width);
    InspectorColumns initial = inspector_columns(view, width);
    assert(width - INSPECTOR_VALUE_INSET - initial.value_x >= 9 * (int)strlen("DOUBLE_PLAY_DISABLED (0)"));
    SDL_Event click = {.button = {.type = SDL_EVENT_MOUSE_BUTTON_DOWN, .button = SDL_BUTTON_LEFT,
                                  .x = (float)(initial.value_x - 4), .y = INSPECTOR_HEADER + 8}};
    inspector_event(view, &click);
    SDL_Event move = {.motion = {.type = SDL_EVENT_MOUSE_MOTION, .state = SDL_BUTTON_LMASK,
                                 .x = click.button.x + 40}};
    inspector_event(view, &move);
    InspectorColumns resized = inspector_columns(view, width);
    assert(resized.type_x == initial.type_x && resized.value_x == initial.value_x + 40);
    click.button.type = SDL_EVENT_MOUSE_BUTTON_UP;
    inspector_event(view, &click);
    move.motion.x += 20;
    inspector_event(view, &move);
    assert(inspector_columns(view, width).value_x == resized.value_x);

    click.button.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    click.button.x = (float)(resized.type_x - 4);
    inspector_event(view, &click);
    move.motion.x = (float)width;
    inspector_event(view, &move);
    InspectorColumns clamped = inspector_columns(view, width);
    assert(clamped.type_x > initial.type_x && clamped.type_x < clamped.value_x);
    assert(clamped.value_x == resized.value_x);
    click.button.type = SDL_EVENT_MOUSE_BUTTON_UP;
    inspector_event(view, &click);
}

static void test_range_and_snapshot(void) {
    assert(SDL_Init(SDL_INIT_VIDEO));
    SDL_Window *game = SDL_CreateWindow("game", 640, 480, 0);
    Inspector view = {0};
    assert(game && inspector_open(&view, &root, data, game));
    test_column_resize(&view);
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
    SDL_Event wheel = {.wheel = {.type = SDL_EVENT_MOUSE_WHEEL, .y = -1,
                                 .direction = SDL_MOUSEWHEEL_NORMAL}};
    inspector_event(&view, &wheel);
    assert(view.first == 3);
    wheel.wheel.direction = SDL_MOUSEWHEEL_FLIPPED;
    inspector_event(&view, &wheel);
    assert(view.first == 6);
    wheel.wheel.y = 1;
    inspector_event(&view, &wheel);
    assert(view.first == 3);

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
    assert(!strcmp(text, "SAMPLE"));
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
    bool debug, floating;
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
            assert(((SDL_GetWindowFlags(windows[i]) & SDL_WINDOW_ALWAYS_ON_TOP) != 0) ==
                   run->floating);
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
    test_character_values();
    test_narrow_labels();
    test_range_and_snapshot();
    char *args[] = {"test", "--marquee", "--debug", "--smooth-notes", "--float"};
    for (int argc = 2; argc <= 5; ++argc) {
        TestRun run = {.debug = argc >= 3, .floating = argc >= 5};
        TwinkleDesktopApp app = {
            .window_title = "game", .step = step, .render = render, .render_layer = layer,
            .debug_root = &root, .debug_state = data, .userdata = &run, .audio_tick = audio
        };
        assert(twinkle_desktop_run(&app, argc, args) == 0 && run.ticks == 3);
    }
    puts("test_inspector: ok");
}
