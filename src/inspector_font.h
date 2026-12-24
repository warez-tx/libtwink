#ifndef TWINKLE_INSPECTOR_FONT_H
#define TWINKLE_INSPECTOR_FONT_H

#include <SDL3/SDL.h>

typedef struct InspectorFont {
    SDL_Texture *atlas;
    int scale;
    SDL_FRect glyph[128];
} InspectorFont;

#ifdef TWINKLE_WITH_FREETYPE
#include <ft2build.h>
#include FT_FREETYPE_H

static FT_Face inspector_face(FT_Library library) {
    const char *paths[] = {
        SDL_getenv("TWINKLE_DEBUG_FONT"),
        "/System/Library/Fonts/Menlo.ttc",
        "/System/Library/Fonts/Monaco.ttf",
        "/usr/share/fonts/truetype/jetbrains-mono/JetBrainsMono-Regular.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
        "/usr/share/fonts/TTF/DejaVuSansMono.ttf",
        "/usr/share/fonts/dejavu-sans-mono-fonts/DejaVuSansMono.ttf",
        "C:/Windows/Fonts/consola.ttf",
    };
    FT_Face face;
    for (size_t i = 0; i < SDL_arraysize(paths); ++i)
        if (paths[i] && !FT_New_Face(library, paths[i], 0, &face)) return face;
    return NULL;
}

/* Rasterize ASCII once per pixel density. Keep only a small alpha atlas. */
static bool inspector_font(InspectorFont *font, SDL_Renderer *renderer, int scale) {
    FT_Library library;
    if (FT_Init_FreeType(&library)) return SDL_SetError("Cannot initialize FreeType");
    FT_Face face = inspector_face(library);
    if (!face || FT_Set_Pixel_Sizes(face, 0, 15 * scale)) {
        if (face) FT_Done_Face(face);
        FT_Done_FreeType(library);
        return SDL_SetError("Set TWINKLE_DEBUG_FONT to a monospace TTF file");
    }
    const int cell = 24 * scale;
    SDL_Surface *surface = SDL_CreateSurface(16 * cell, 6 * cell, SDL_PIXELFORMAT_RGBA32);
    InspectorFont next = {.scale = scale};
    if (surface) {
        for (int c = 32; c < 127; ++c) {
            if (FT_Load_Char(face, c, FT_LOAD_RENDER) != 0) continue;
            FT_GlyphSlot glyph = face->glyph;
            const FT_Bitmap *mask = &glyph->bitmap;
            int x = (c % 16) * cell, y = ((c - 32) / 16) * cell;
            next.glyph[c] = (SDL_FRect){x + 2.0f * scale, y + 2.0f * scale,
                                        13.0f * scale, 20.0f * scale};
            if (mask->pixel_mode != FT_PIXEL_MODE_GRAY) continue;
            for (int j = 0; j < (int)mask->rows; ++j) {
                int dy = j + 17 * scale - glyph->bitmap_top;
                if (dy < 0 || dy >= cell) continue;
                for (int i = 0; i < (int)mask->width; ++i) {
                    int dx = i + 4 * scale + glyph->bitmap_left;
                    if (dx < 0 || dx >= cell) continue;
                    Uint8 *p = (Uint8 *)surface->pixels + (y + dy) * surface->pitch + (x + dx) * 4;
                    p[0] = p[1] = p[2] = 255;
                    p[3] = mask->buffer[j * mask->pitch + i];
                }
            }
        }
        next.atlas = SDL_CreateTextureFromSurface(renderer, surface);
        SDL_DestroySurface(surface);
    }
    FT_Done_Face(face);
    FT_Done_FreeType(library);
    if (!next.atlas) return false;
    if (font->atlas) SDL_DestroyTexture(font->atlas);
    *font = next;
    return true;
}
#else
static bool inspector_font(InspectorFont *font, SDL_Renderer *renderer, int scale) {
    (void)font; (void)renderer; (void)scale;
    return SDL_SetError("Rebuild with FreeType (brew install freetype or install libfreetype-dev)");
}
#endif

#endif
