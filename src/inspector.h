/* Private to desktop.c: older ports compile the desktop sources by name. */
#ifndef TWINKLE_INSPECTOR_H
#define TWINKLE_INSPECTOR_H

#include "twinkle/debug.h"
#include "inspector_font.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct InspectorRow {
    const TwinkleDebugField *field;
    size_t offset, index, range;
    int depth;
    bool open, sampled;
    Uint64 previous, changed_until;
} InspectorRow;

typedef enum InspectorDivider {
    INSPECTOR_DIVIDER_NONE,
    INSPECTOR_DIVIDER_TYPE,
    INSPECTOR_DIVIDER_VALUE
} InspectorDivider;

typedef struct Inspector {
    SDL_Window *window;
    SDL_Renderer *renderer;
    InspectorFont font;
    const unsigned char *state;
    unsigned char *snapshot;
    InspectorRow *rows;
    int count, first, selected;
    float scroll;
    float type_column, value_column;
    InspectorDivider divider;
    int divider_offset;
    Uint64 next_draw;
} Inspector;

/* Store only expanded rows. Split large arrays into at most 64 children
 * per level, without reading or allocating storage for their elements. */
static void inspector_toggle(Inspector *view, int at) {
    InspectorRow parent = view->rows[at];
    const TwinkleDebugField *field = parent.field;
    if (!field->count) return;
    if (parent.open) {
        int end = at + 1;
        while (end < view->count && view->rows[end].depth > parent.depth) ++end;
        memmove(view->rows + at + 1, view->rows + end, (view->count - end) * sizeof *view->rows);
        view->count -= end - at - 1;
        view->rows[at].open = false;
        return;
    }

    size_t length = parent.range ? parent.range : field->count;
    size_t chunk = 1;
    if (field->kind == TWINKLE_DEBUG_ARRAY)
        while (length > 64 * chunk) chunk *= 64;
    int add = (int)((length + chunk - 1) / chunk);
    InspectorRow *rows = realloc(view->rows, (view->count + add) * sizeof *rows);
    if (!rows) return;
    view->rows = rows;
    memmove(rows + at + 1 + add, rows + at + 1, (view->count - at - 1) * sizeof *rows);
    view->count += add;
    rows[at].open = true;
    for (int i = 0; i < add; ++i) {
        InspectorRow child = {.depth = parent.depth + 1, .offset = parent.offset};
        if (field->kind == TWINKLE_DEBUG_STRUCT) {
            child.field = &field->children[i];
            child.offset += child.field->offset;
        } else {
            child.index = (parent.range ? parent.index : 0) + i * chunk;
            if (chunk > 1) {
                child.field = field;
                child.range = SDL_min(chunk, length - i * chunk);
            } else {
                child.field = field->children;
                child.offset += child.index * child.field->size;
            }
        }
        rows[at + 1 + i] = child;
    }
}

static void inspector_close(Inspector *view) {
    if (view->font.atlas) SDL_DestroyTexture(view->font.atlas);
    if (view->renderer) SDL_DestroyRenderer(view->renderer);
    if (view->window) SDL_DestroyWindow(view->window);
    free(view->snapshot);
    free(view->rows);
    *view = (Inspector){0};
}

static bool inspector_open(Inspector *view, const TwinkleDebugField *root,
                           const void *state, SDL_Window *game) {
    if (!root || !state) return SDL_SetError("This port does not provide a debug layout");
    view->rows = calloc(1, sizeof *view->rows);
    if (!view->rows) return SDL_OutOfMemory();
    view->state = state;
    view->rows[0].field = root;
    view->count = 1;
    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN |
                            SDL_WINDOW_HIGH_PIXEL_DENSITY |
                            (SDL_GetWindowFlags(game) & SDL_WINDOW_ALWAYS_ON_TOP);
    if (!SDL_CreateWindowAndRenderer("State inspector", 720, 690, flags,
                                     &view->window, &view->renderer)) {
        inspector_close(view);
        return false;
    }
    SDL_SetWindowMinimumSize(view->window, 520, 240);
    SDL_SetRenderVSync(view->renderer, 0);
    int scale = SDL_max(1, (int)SDL_ceilf(SDL_GetWindowPixelDensity(view->window)));
    if (!inspector_font(&view->font, view->renderer, scale)) {
        inspector_close(view);
        return false;
    }
    int x, y, w;
    SDL_Rect bounds;
    if (SDL_GetWindowPosition(game, &x, &y) && SDL_GetWindowSize(game, &w, NULL) &&
        SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(game), &bounds)) {
        int available = bounds.w - w - 24;
        int width = SDL_clamp(available, 520, 720);
        int height = SDL_clamp(bounds.h - 64, 240, 690);
        SDL_SetWindowSize(view->window, width, height);
        int left = x + w + 12;
        if (left + width > bounds.x + bounds.w) {
            left = bounds.x + bounds.w - width - 6;
            if (available >= width) SDL_SetWindowPosition(game, left - w - 12, y);
        }
        SDL_SetWindowPosition(view->window, left, bounds.y + 32);
    }
    inspector_toggle(view, 0);
    SDL_ShowWindow(view->window);
    SDL_RaiseWindow(game);
    return true;
}

#define INSPECTOR_HEADER 56
#define INSPECTOR_TOP 86
#define INSPECTOR_LINE 26
#define INSPECTOR_FOOT 32
#define INSPECTOR_MIN_FIELD_WIDTH 108
#define INSPECTOR_MIN_TYPE_WIDTH 72
#define INSPECTOR_MIN_VALUE_WIDTH 116
#define INSPECTOR_VALUE_INSET 20

typedef struct InspectorColumns {
    int type_x, value_x;
} InspectorColumns;

static InspectorColumns inspector_columns(const Inspector *view, int width) {
    int default_value = SDL_min(width * 65 / 100, width - INSPECTOR_VALUE_INSET - 24 * 9);
    int value_x = view->value_column > 0 ? (int)SDL_roundf(view->value_column * width) : default_value;
    int type_x = view->type_column > 0 ? (int)SDL_roundf(view->type_column * width) :
                 SDL_min(width * 39 / 100, default_value - 108);
    value_x = SDL_clamp(value_x, INSPECTOR_MIN_FIELD_WIDTH + INSPECTOR_MIN_TYPE_WIDTH,
                       width - INSPECTOR_MIN_VALUE_WIDTH);
    type_x = SDL_clamp(type_x, INSPECTOR_MIN_FIELD_WIDTH, value_x - INSPECTOR_MIN_TYPE_WIDTH);
    return (InspectorColumns){type_x, value_x};
}

static int inspector_page(Inspector *view, int *width) {
    int w, h;
    SDL_GetWindowSize(view->window, &w, &h);
    if (width) *width = w;
    return SDL_max(1, (h - INSPECTOR_TOP - INSPECTOR_FOOT) / INSPECTOR_LINE);
}

static void inspector_freeze(Inspector *view) {
    if (view->snapshot) {
        free(view->snapshot);
        view->snapshot = NULL;
    } else {
        size_t size = view->rows[0].field->size;
        view->snapshot = malloc(size);
        if (view->snapshot) memcpy(view->snapshot, view->state, size);
    }
}

static void inspector_event(Inspector *view, const SDL_Event *ev) {
    int width, page = inspector_page(view, &width);
    int selected = view->selected;
    bool follow = false;
    switch (ev->type) {
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        inspector_close(view);
        return;
    case SDL_EVENT_MOUSE_WHEEL: {
        /* SDL's delta already reflects the system scroll direction. */
        view->scroll += ev->wheel.y * 3;
        view->first -= (int)view->scroll;
        view->scroll -= (int)view->scroll;
        break;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN: {
        if (ev->button.button != SDL_BUTTON_LEFT) return;
        int x = (int)ev->button.x;
        int y = (int)ev->button.y;
        if (x >= width - 9 && y >= INSPECTOR_TOP && y < INSPECTOR_TOP + page * INSPECTOR_LINE) {
            view->first = (y - INSPECTOR_TOP) * view->count / (page * INSPECTOR_LINE) - page / 2;
        } else if (y >= INSPECTOR_HEADER && y < INSPECTOR_TOP) {
            InspectorColumns columns = inspector_columns(view, width);
            if (abs(x - (columns.type_x - 4)) <= 6) {
                view->divider = INSPECTOR_DIVIDER_TYPE;
                view->divider_offset = columns.type_x - x;
            } else if (abs(x - (columns.value_x - 4)) <= 6) {
                view->divider = INSPECTOR_DIVIDER_VALUE;
                view->divider_offset = columns.value_x - x;
            }
        } else if (y < INSPECTOR_TOP) {
            if (y < 12 || y >= 44) return;
            if (x >= width - 116 && x < width - 16) inspector_freeze(view);
            else if (x >= width - 262 && x < width - 126) {
                if (view->rows[0].open) inspector_toggle(view, 0);
                inspector_toggle(view, 0);
                selected = view->first = 0;
            }
        } else if (y < INSPECTOR_TOP + page * INSPECTOR_LINE) {
            int at = view->first + (y - INSPECTOR_TOP) / INSPECTOR_LINE;
            if (at >= view->count) return;
            selected = at;
            inspector_toggle(view, at);
        }
        break;
    }
    case SDL_EVENT_MOUSE_MOTION: {
        if (!view->divider) return;
        if (!(ev->motion.state & SDL_BUTTON_LMASK)) {
            view->divider = INSPECTOR_DIVIDER_NONE;
            break;
        }
        InspectorColumns columns = inspector_columns(view, width);
        int x = (int)ev->motion.x + view->divider_offset;
        if (view->divider == INSPECTOR_DIVIDER_TYPE) {
            x = SDL_clamp(x, INSPECTOR_MIN_FIELD_WIDTH, columns.value_x - INSPECTOR_MIN_TYPE_WIDTH);
            view->type_column = (float)x / width;
        } else {
            x = SDL_clamp(x, columns.type_x + INSPECTOR_MIN_TYPE_WIDTH, width - INSPECTOR_MIN_VALUE_WIDTH);
            view->value_column = (float)x / width;
        }
        break;
    }
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (ev->button.button != SDL_BUTTON_LEFT || !view->divider) return;
        view->divider = INSPECTOR_DIVIDER_NONE;
        break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        view->divider = INSPECTOR_DIVIDER_NONE;
        break;
    case SDL_EVENT_KEY_DOWN: {
        InspectorRow *row = &view->rows[selected];
        follow = true;
        switch (ev->key.scancode) {
        case SDL_SCANCODE_ESCAPE: inspector_close(view); return;
        case SDL_SCANCODE_SPACE: if (!ev->key.repeat) inspector_freeze(view); break;
        case SDL_SCANCODE_UP: --selected; break;
        case SDL_SCANCODE_DOWN: ++selected; break;
        case SDL_SCANCODE_PAGEUP: selected -= page; break;
        case SDL_SCANCODE_PAGEDOWN: selected += page; break;
        case SDL_SCANCODE_HOME: selected = 0; break;
        case SDL_SCANCODE_END: selected = view->count - 1; break;
        case SDL_SCANCODE_RETURN: inspector_toggle(view, selected); break;
        case SDL_SCANCODE_RIGHT:
            if (!row->open) inspector_toggle(view, selected);
            else ++selected;
            break;
        case SDL_SCANCODE_LEFT:
            if (row->open) inspector_toggle(view, selected);
            else while (selected && view->rows[selected].depth >= row->depth) --selected;
            break;
        default: return;
        }
        break;
    }
    case SDL_EVENT_WINDOW_EXPOSED:
    case SDL_EVENT_WINDOW_RESTORED:
    case SDL_EVENT_WINDOW_RESIZED: break;
    default: return;
    }
    view->selected = SDL_clamp(selected, 0, view->count - 1);
    if (follow) view->first = SDL_clamp(view->first, view->selected - page + 1, view->selected);
    view->first = SDL_clamp(view->first, 0, SDL_max(0, view->count - page));
    view->next_draw = 0;
}

static void inspector_color(SDL_Renderer *r, Uint32 rgb) {
    SDL_SetRenderDrawColor(r, rgb >> 16, rgb >> 8, rgb, 255);
}

static void inspector_box(SDL_Renderer *r, int x, int y, int w, int h, Uint32 color) {
    SDL_FRect box = {(float)x, (float)y, (float)w, (float)h};
    inspector_color(r, color);
    SDL_RenderFillRect(r, &box);
}

static void inspector_text(Inspector *view, int x, int y, Uint32 color, const char *text) {
    SDL_Texture *atlas = view->font.atlas;
    SDL_SetTextureColorMod(atlas, color >> 16, color >> 8, color);
    SDL_FRect dest = {(float)x - 2, (float)y - 10, 13, 20};
    for (; *text; ++text, dest.x += 9) {
        unsigned char c = (unsigned char)*text;
        if (c <= 32 || c >= 127) continue;
        SDL_RenderTexture(view->renderer, atlas, &view->font.glyph[c], &dest);
    }
}

static void inspector_column_text(Inspector *view, int x, int y, int end, Uint32 color,
                                  const char *text) {
    int room = (end - x - 8) / 9;
    if (room <= 0) return;
    if (strlen(text) <= (size_t)room) {
        inspector_text(view, x, y, color, text);
    } else {
        char shortened[96];
        room = SDL_min(room, (int)sizeof shortened - 1);
        if (room > 3) snprintf(shortened, sizeof shortened, "%.*s...", room - 3, text);
        else snprintf(shortened, sizeof shortened, "%.*s", room, text);
        inspector_text(view, x, y, color, shortened);
    }
}

static bool inspector_is_char(const TwinkleDebugField *field) {
    return field->size == 1 && !field->label &&
           (field->kind == TWINKLE_DEBUG_SIGNED || field->kind == TWINKLE_DEBUG_UNSIGNED) &&
           field->type && !strcmp(field->type, "char");
}

/* The inspector font covers ASCII. Escape other bytes instead of hiding them. */
static size_t inspector_escape_char(unsigned char ch, char quote, char escaped[5]) {
    if (ch == quote || ch == '\\') {
        escaped[0] = '\\';
        escaped[1] = (char)ch;
        return 2;
    }
    if (ch >= 32 && ch < 127) {
        escaped[0] = (char)ch;
        return 1;
    }
    const char *escape = ch == '\0' ? "\\0" : ch == '\n' ? "\\n" :
                         ch == '\r' ? "\\r" : ch == '\t' ? "\\t" : NULL;
    if (escape) {
        memcpy(escaped, escape, 2);
        return 2;
    }
    snprintf(escaped, 5, "\\x%02X", (unsigned)ch);
    return 4;
}

static void inspector_string(const unsigned char *src, size_t length, char *text, size_t capacity) {
    while (length && !*src) {
        ++src;
        --length;
    }
    while (length && !src[length - 1]) --length;

    size_t used = 0;
    text[used++] = '"';
    for (size_t i = 0; i < length; ++i) {
        char escaped[5];
        size_t n = inspector_escape_char(src[i], '"', escaped);
        bool more = i + 1 < length;
        if (used + n + (more ? 5 : 2) > capacity) {
            memcpy(text + used, "...", 3);
            used += 3;
            break;
        }
        memcpy(text + used, escaped, n);
        used += n;
    }
    text[used++] = '"';
    text[used] = '\0';
}

static void inspector_labeled_value(char *text, size_t capacity, const char *label, int64_t value) {
    if (!capacity) return;
    char number[32];
    snprintf(number, sizeof number, " (%lld)", (long long)value);
    size_t length = strlen(label);
    size_t tail = strlen(number);
    size_t room = capacity - 1;
    if (room < tail + SDL_min(length, 4)) tail = 0;
    room -= tail;
    if (length <= room) {
        memcpy(text, label, length);
    } else {
        length = room;
        if (room >= 4) {
            memcpy(text, label, room - 3);
            memcpy(text + room - 3, "...", 3);
        } else {
            memcpy(text, label, room);
        }
    }
    memcpy(text + length, number, tail);
    text[length + tail] = '\0';
}

static void inspector_value(InspectorRow *row, const unsigned char *base, Uint64 now,
                            char *text, size_t capacity) {
    const TwinkleDebugField *field = row->field;
    if (field->kind == TWINKLE_DEBUG_STRUCT) {
        snprintf(text, capacity, "{%zu}", field->count);
        return;
    }
    if (field->kind == TWINKLE_DEBUG_ARRAY) {
        if (!row->range && capacity >= 6 && field->children && inspector_is_char(field->children))
            inspector_string(base + row->offset, SDL_min(field->count, field->size), text, capacity);
        else
            snprintf(text, capacity, "[%zu]", row->range ? row->range : field->count);
        return;
    }
    /* Packed members may be unaligned. Pointers are numbers, never followed. */
    const unsigned char *src = base + row->offset;
    Uint64 value = 0;
    if (field->size == 1) value = *src;
    else if (field->size == 2) { Uint16 v; memcpy(&v, src, 2); value = v; }
    else if (field->size == 4) { Uint32 v; memcpy(&v, src, 4); value = v; }
    else if (field->size == 8) memcpy(&value, src, 8);
    else { snprintf(text, capacity, "?"); return; }
    if (row->sampled && row->previous != value) row->changed_until = now + 450;
    row->previous = value;
    row->sampled = true;
    if (inspector_is_char(field)) {
        char escaped[5];
        int n = (int)inspector_escape_char(*src, '\'', escaped);
        snprintf(text, capacity, "'%.*s'", n, escaped);
        return;
    }
    if (field->kind == TWINKLE_DEBUG_POINTER) {
        snprintf(text, capacity, "0x%llx", (unsigned long long)value);
        return;
    }
    if (field->kind == TWINKLE_DEBUG_SIGNED) {
        Uint64 sign = (Uint64)1 << (field->size * 8 - 1);
        value = (value ^ sign) - sign;
    } else if (value > INT64_MAX) {
        snprintf(text, capacity, "%llu", (unsigned long long)value);
        return;
    }
    const char *label = field->label ? field->label(base, (int64_t)value) : NULL;
    if (label && *label) inspector_labeled_value(text, capacity, label, (int64_t)value);
    else snprintf(text, capacity, "%lld", (long long)value);
}

static void inspector_button(Inspector *view, int x, int width, const char *text, Uint32 color) {
    SDL_Renderer *r = view->renderer;
    inspector_box(r, x + 2, 12, width - 4, 32, color);
    inspector_box(r, x, 14, width, 28, color);
    inspector_text(view, x + (width - 9 * (int)strlen(text)) / 2, 28, 0xf2f5fa, text);
}

static void inspector_arrow(SDL_Renderer *r, int x, int y, bool open) {
    for (int i = -5; i <= 5; ++i) {
        int d = 2 - abs(i);
        if (open) inspector_box(r, x + i, y + d, 1, 2, 0x96a5ba);
        else inspector_box(r, x + d, y + i, 2, 1, 0x96a5ba);
    }
}

static void inspector_draw(Inspector *view) {
    if (!view->window) return;
    Uint64 now = SDL_GetTicks();
    if (now < view->next_draw) return;
    view->next_draw = now + 100;
    if (SDL_GetWindowFlags(view->window) & SDL_WINDOW_MINIMIZED) return;
    SDL_Renderer *r = view->renderer;
    int width, page = inspector_page(view, &width);
    int footer = INSPECTOR_TOP + page * INSPECTOR_LINE;
    const Uint32 muted = 0x9ba7b8, accent = 0x6fe0bc, bright = 0xe8edf5;
    float density = SDL_GetWindowPixelDensity(view->window);
    int scale = SDL_max(1, (int)SDL_ceilf(density));
    if (scale != view->font.scale) inspector_font(&view->font, r, scale);
    SDL_SetRenderScale(r, density, density);
    inspector_color(r, 0x15181e);
    SDL_RenderClear(r);
    InspectorColumns columns = inspector_columns(view, width);
    int type_x = columns.type_x, value_x = columns.value_x;
    inspector_box(r, 0, 0, width, INSPECTOR_HEADER, 0x20242c);
    inspector_text(view, 18, 28, bright, view->rows[0].field->type);
    Uint32 mode = view->snapshot ? 0xfbbf78 : accent;
    inspector_box(r, 120, 25, 8, 6, mode);
    inspector_box(r, 121, 24, 6, 8, mode);
    inspector_text(view, 136, 28, mode, view->snapshot ? "Frozen" : "Live  10 Hz");
    inspector_button(view, width - 262, 136, "Collapse all", 0x343a46);
    inspector_button(view, width - 116, 100, view->snapshot ? "Resume" : "Freeze", 0x3758a5);
    inspector_box(r, 0, INSPECTOR_HEADER, width, INSPECTOR_TOP - INSPECTOR_HEADER - 1, 0x1a1e25);
    inspector_box(r, type_x - 4, INSPECTOR_HEADER + 5, 2, 19,
                  view->divider == INSPECTOR_DIVIDER_TYPE ? accent : 0x627894);
    inspector_box(r, value_x - 4, INSPECTOR_HEADER + 5, 2, 19,
                  view->divider == INSPECTOR_DIVIDER_VALUE ? accent : 0x627894);
    inspector_text(view, 18, 70, muted, "Field");
    inspector_text(view, type_x, 70, muted, "Type");
    inspector_text(view, value_x, 70, muted, "Value");
    inspector_box(r, 0, 85, width, 1, 0x333943);

    for (int i = 0; i < page && i + view->first < view->count; ++i) {
        int at = view->first + i, y = INSPECTOR_TOP + i * INSPECTOR_LINE;
        InspectorRow *row = &view->rows[at];
        const TwinkleDebugField *field = row->field;
        char label[96], value[64];
        if (row->range) snprintf(label, sizeof label, "[%zu..%zu]", row->index, row->index + row->range - 1);
        else if (!field->name) snprintf(label, sizeof label, "[%zu]", row->index);
        else snprintf(label, sizeof label, "%s", field->name);
        int depth = SDL_min(row->depth, SDL_max(0, (type_x - 82) / 18));
        int x = 22 + depth * 18;
        size_t capacity = SDL_clamp((width - INSPECTOR_VALUE_INSET - value_x) / 9 + 1, 1, (int)sizeof value);
        inspector_value(row, view->snapshot ? view->snapshot : view->state, now, value, capacity);
        bool changed = row->changed_until > now;
        if (at == view->selected) {
            inspector_box(r, 0, y, width, INSPECTOR_LINE, 0x233451);
            inspector_box(r, 0, y, 3, INSPECTOR_LINE, 0x739fff);
        } else if (changed) inspector_box(r, 0, y, width, INSPECTOR_LINE, 0x30281f);
        int right = width - INSPECTOR_VALUE_INSET - 9 * (int)strlen(value);
        int middle = y + INSPECTOR_LINE / 2;
        for (int level = 1; level < depth; ++level)
            inspector_box(r, 22 + level * 18, y, 1, INSPECTOR_LINE, 0x343b48);
        if (field->count) inspector_arrow(r, x, middle, row->open);
        inspector_column_text(view, x + 15, middle, type_x, field->count ? 0x9cc1ff : bright, label);
        if (!row->range)
            inspector_column_text(view, type_x, middle, value_x, muted, field->type);
        inspector_text(view, right, middle, changed ? 0xffbe76 : field->count ? muted : accent, value);
    }
    if (view->count > page) {
        int height = footer - INSPECTOR_TOP, thumb = SDL_max(8, height * page / view->count);
        int y = INSPECTOR_TOP + (height - thumb) * view->first / (view->count - page);
        inspector_box(r, width - 5, y, 4, thumb, 0x627894);
    }
    char status[96];
    InspectorRow *row = &view->rows[view->selected];
    size_t stride = row->range ? row->field->children->size : 0;
    snprintf(status, sizeof status, "+0x%zX   %zu B   %s", row->offset + row->index * stride,
             row->range ? row->range * stride : row->field->size, row->field->type);
    inspector_box(r, 0, footer, width, INSPECTOR_FOOT + INSPECTOR_LINE, 0x20242c);
    inspector_text(view, 18, footer + 16, muted, status);
    SDL_RenderPresent(r);
}

#endif
