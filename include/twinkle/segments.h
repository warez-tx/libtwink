#ifndef TWINKLE_SEGMENTS_H
#define TWINKLE_SEGMENTS_H

#include <SDL3/SDL.h>
#include "twinkle/io.h"

/* Bemani Twinklele 9-column 14-segment cabinet LED marquee renderer (SDL3).
 *
 *     a
 *   f inj b
 *    g   h
 *   e kol c
 *     d   p
 */
enum {
    TWINKLE_DISPLAY_WIDTH = 640,
    TWINKLE_DISPLAY_GAME_HEIGHT = 480,
    TWINKLE_DISPLAY_MARQUEE_HEIGHT = 64,
    TWINKLE_DISPLAY_HEIGHT = TWINKLE_DISPLAY_GAME_HEIGHT + TWINKLE_DISPLAY_MARQUEE_HEIGHT
};

static inline const char *twinkle_segment_glyph(unsigned char code) {
    static const char *const letters[] = {
        "abcefgh", "abcdhno", "adef", "abcdno", "adefgh", "aefgh",
        "acdefh", "bcefgh", "adno", "bcde", "efgjl", "def", "bcefij",
        "bcefil", "abcdef", "abefgh", "abcdefl", "abefghl", "acdfgh",
        "ano", "bcdef", "efjk", "bcefkl", "ijkl", "ijo", "adjk"
    };
    static const char *const digits[] = {
        "abcdefjk", "bc", "abdegh", "abcdgh", "bcfgh",
        "acdfgh", "acdefgh", "abc", "abcdefgh", "abcdfgh"
    };
    if (code >= '0' && code <= '9') return digits[code - '0'];
    switch (code) {
        case 'm': case '.': return "p";
        case 'q': case '\'': return "n";
        case 'u': case ',': return "pr";
        case '"': return "fn";
        case '?': return "abhop";
        case '!': return "nop";
        case '(': return "jl";
        case ')': return "ik";
        case '-': return "gh";
        case '/': return "jk";
        case '+': return "ghno";
        case '&': return "adefgil";
        default: break;
    }
    if (code >= 'a' && code <= 'z') code = (unsigned char)(code - ('a' - 'A'));
    return (code >= 'A' && code <= 'Z') ? letters[code - 'A'] : "";
}

static inline bool twinkle_draw_marquee_segments(
    SDL_Renderer *renderer,
    const unsigned char columns[TWINKLE_MARQUEE_COLUMNS],
    int top) {
    static const struct { char id; int x1, y1, x2, y2; } bars[] = {
        {'a', 2,0, 24,0}, {'b', 26,2, 26,18}, {'c', 26,22, 26,38},
        {'d', 2,40, 24,40}, {'e', 0,22, 0,38}, {'f', 0,2, 0,18},
        {'g', 2,20, 12,20}, {'h', 14,20, 24,20},
        {'i', 4,4, 11,17}, {'j', 22,4, 15,17},
        {'k', 11,23, 4,36}, {'l', 15,23, 22,36},
        {'n', 13,3, 13,17}, {'o', 13,23, 13,35},
        {'p', 13,37, 13,42}, {'r', 12,40, 8,45}
    };
    const SDL_FRect strip = { 0.0f, (float)top, (float)TWINKLE_DISPLAY_WIDTH, (float)TWINKLE_DISPLAY_MARQUEE_HEIGHT };
    const SDL_FRect glass = { 138.0f, (float)(top + 4), 364.0f, 56.0f };
    if (!SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255) || !SDL_RenderFillRect(renderer, &strip) ||
        !SDL_SetRenderDrawColor(renderer, 13, 5, 6, 255) || !SDL_RenderFillRect(renderer, &glass)) {
        return false;
    }

    SDL_Vertex vertices[TWINKLE_MARQUEE_COLUMNS * SDL_arraysize(bars) * 6];
    int indices[TWINKLE_MARQUEE_COLUMNS * SDL_arraysize(bars) * 12];
    int count = 0, used = 0;
    for (int col = 0; col < TWINKLE_MARQUEE_COLUMNS; ++col) {
        const char *glyph = twinkle_segment_glyph(columns[col]);
        for (int i = 0; i < (int)SDL_arraysize(bars); ++i) {
            bool lit = SDL_strchr(glyph, bars[i].id) != NULL;
            if (!lit && (bars[i].id == 'p' || bars[i].id == 'r')) continue;
            SDL_FColor color = lit ? (SDL_FColor){ 1.0f, 0.15f, 0.07f, 1.0f }
                                   : (SDL_FColor){ 0.135f, 0.042f, 0.044f, 1.0f };
            float x = (float)(155 + 38 * col + bars[i].x1);
            float y = (float)(top + 12 + bars[i].y1);
            float dx = (float)(bars[i].x2 - bars[i].x1);
            float dy = (float)(bars[i].y2 - bars[i].y1);
            float radius = 2.0f / SDL_sqrtf(dx * dx + dy * dy);
            float u = dx * radius, v = dy * radius;
            SDL_FPoint points[6] = {
                { x, y }, { x + u - v, y + v + u }, { x + dx - u - v, y + dy - v + u },
                { x + dx, y + dy }, { x + dx - u + v, y + dy - v - u }, { x + u + v, y + v - u }
            };
            for (int j = 1; j <= 4; ++j) {
                indices[used++] = count;
                indices[used++] = count + j;
                indices[used++] = count + j + 1;
            }
            for (int j = 0; j < 6; ++j) {
                vertices[count++] = (SDL_Vertex){ points[j], color, { 0.0f, 0.0f } };
            }
        }
    }
    return SDL_RenderGeometry(renderer, NULL, vertices, count, indices, used);
}

#endif /* TWINKLE_SEGMENTS_H */
