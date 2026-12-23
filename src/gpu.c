#include "twinkle/gpu.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    PRIM_SPRITE = 1,
    PRIM_LINE = 2,
    PRIM_RECT = 3,
    MAX_ARCHIVES = 128,
    MAX_RECTS = 1024
};

typedef struct {
    int next;
    int x, y, w, h, u, v, source_w, source_h;
    TwinkleTexPage page;
    const uint8_t *clut;
    uint32_t attr;
    int r, g, b;
    int moving, y_frac, velocity, limit;
} SpritePacket;

typedef struct {
    int next;
    int x0, y0, x1, y1;
    uint8_t r, g, b;
} LinePacket;

typedef struct {
    int next;
    int x0, y0, x1, y1;
    uint8_t r, g, b, a;
} RectPacket;

typedef struct {
    TwinkleTexPage page;
    const uint8_t *clut;
    uint8_t *owned;
} TimSlot;

struct TwinkleGpu {
    uint8_t *palettes[TWINKLE_GPU_MAX_PALETTES];
    TwinkleTexPage pages[TWINKLE_GPU_MAX_PAGES];
    TimSlot tims[TWINKLE_GPU_MAX_TIMS];
    uint8_t *owned_archives[MAX_ARCHIVES];
    int owned_archive_count;

    /* PSX ordering table: encoded index = (kind << 16) | slot, 0 = empty.
     * Later inserts at equal priority draw first (LIFO per priority). */
    int heads[TWINKLE_GPU_OT_LEVELS];
    SpritePacket sprites[TWINKLE_GPU_MAX_SPRITES + 1];
    LinePacket lines[TWINKLE_GPU_MAX_LINES + 1];
    RectPacket rects[MAX_RECTS + 1];
    int sprite_count;
    int line_count;
    int rect_count;
    int visible;
};

static uint32_t read_u32(const uint8_t *p) {
    uint32_t v;
    memcpy(&v, p, 4);
    return v;
}

static int encode_node(int kind, int idx) {
    return (kind << 16) | idx;
}

TwinkleGpu *twinkle_gpu_create(void) {
    TwinkleGpu *gpu = (TwinkleGpu *)calloc(1, sizeof(*gpu));
    if (gpu) gpu->visible = 1;
    return gpu;
}

void twinkle_gpu_destroy(TwinkleGpu *gpu) {
    if (!gpu) return;
    for (int i = 0; i < gpu->owned_archive_count; i++) {
        free(gpu->owned_archives[i]);
    }
    for (int i = 0; i < TWINKLE_GPU_MAX_TIMS; i++) {
        free(gpu->tims[i].owned);
    }
    free(gpu);
}

void twinkle_gpu_begin_frame(TwinkleGpu *gpu) {
    if (!gpu) return;
    memset(gpu->heads, 0, sizeof(gpu->heads));
    gpu->sprite_count = 0;
    gpu->line_count = 0;
    gpu->rect_count = 0;
}

void twinkle_gpu_set_visible(TwinkleGpu *gpu, int enabled) {
    if (gpu) gpu->visible = enabled ? 1 : 0;
}

int twinkle_gpu_is_visible(const TwinkleGpu *gpu) {
    return gpu ? gpu->visible : 0;
}

int twinkle_gpu_parse_mgp(TwinkleGpu *gpu, uint8_t *data, size_t size, int is_palette_archive) {
    if (!gpu || !data || size < 32) return 0;
    uint8_t *p = data;
    while (size >= 32) {
        uint32_t length = read_u32(p + 4);
        uint32_t id = read_u32(p + 12);
        uint32_t format = p[18];
        if (memcmp(p, "MG\0\1", 4) != 0 || length > size || read_u32(p + 20) != 32u ||
            length != (format == 1u ? 16416u : 8224u)) {
            return 0;
        }
        if (is_palette_archive) {
            if (id >= TWINKLE_GPU_MAX_PALETTES || format != 2u) return 0;
            gpu->palettes[id] = p + 32;
        } else {
            if (id >= TWINKLE_GPU_MAX_PAGES || format > 1u || read_u32(p + 24) != 0x800080u) {
                return 0;
            }
            gpu->pages[id] = (TwinkleTexPage){ p + 32, 128, 128, format == 0u };
        }
        size -= length;
        p += length;
    }
    return size == 16 && memcmp(p, "_DATAEND_MGPACK_", 16) == 0;
}

int twinkle_gpu_load_mgp_file(TwinkleGpu *gpu, const char *path, int is_palette_archive) {
    if (!gpu || !path || gpu->owned_archive_count >= MAX_ARCHIVES) return 0;
    FILE *in = fopen(path, "rb");
    if (!in) return 0;
    if (fseek(in, 0, SEEK_END) != 0) {
        fclose(in);
        return 0;
    }
    long fsize = ftell(in);
    if (fsize <= 0 || fseek(in, 0, SEEK_SET) != 0) {
        fclose(in);
        return 0;
    }
    uint8_t *buf = (uint8_t *)malloc((size_t)fsize);
    if (!buf) {
        fclose(in);
        return 0;
    }
    size_t n = fread(buf, 1, (size_t)fsize, in);
    fclose(in);
    if (n != (size_t)fsize || !twinkle_gpu_parse_mgp(gpu, buf, n, is_palette_archive)) {
        free(buf);
        return 0;
    }
    gpu->owned_archives[gpu->owned_archive_count++] = buf;
    return 1;
}

int twinkle_gpu_parse_tim(TwinkleGpu *gpu, int slot, const uint8_t *data, size_t size) {
    if (!gpu || slot < 0 || slot >= TWINKLE_GPU_MAX_TIMS || !data || size < 64) return 0;
    if (read_u32(data) != 16u) return 0;
    uint32_t flags = read_u32(data + 4);
    if (flags != 8u && flags != 9u) return 0;
    int packed4 = (flags == 8u);
    size_t header = packed4 ? 52u : 532u;
    if (size < header + 12u || read_u32(data + 8) != header - 8u ||
        read_u32(data + header) != size - header) {
        return 0;
    }
    uint32_t wh = read_u32(data + header + 8);
    int w = (int)(wh & 0xffffu) * (packed4 ? 4 : 2);
    int h = (int)(wh >> 16);
    if (w <= 0 || h <= 0 || (size_t)w * (size_t)h != (size - header - 12u) * (size_t)(1 + packed4)) {
        return 0;
    }
    gpu->tims[slot].page = (TwinkleTexPage){ data + header + 12u, w, h, packed4 };
    gpu->tims[slot].clut = data + 20u;
    return 1;
}

int twinkle_gpu_load_tim_file(TwinkleGpu *gpu, int slot, const char *path) {
    if (!gpu || slot < 0 || slot >= TWINKLE_GPU_MAX_TIMS || !path) return 0;
    FILE *in = fopen(path, "rb");
    if (!in) return 0;
    if (fseek(in, 0, SEEK_END) != 0) {
        fclose(in);
        return 0;
    }
    long fsize = ftell(in);
    if (fsize <= 0 || fseek(in, 0, SEEK_SET) != 0) {
        fclose(in);
        return 0;
    }
    uint8_t *buf = (uint8_t *)malloc((size_t)fsize);
    if (!buf) {
        fclose(in);
        return 0;
    }
    size_t n = fread(buf, 1, (size_t)fsize, in);
    fclose(in);
    if (n != (size_t)fsize || !twinkle_gpu_parse_tim(gpu, slot, buf, n)) {
        free(buf);
        return 0;
    }
    free(gpu->tims[slot].owned);
    gpu->tims[slot].owned = buf;
    return 1;
}

int twinkle_gpu_page_loaded(const TwinkleGpu *gpu, int page, int palette) {
    return gpu && (unsigned)page < TWINKLE_GPU_MAX_PAGES &&
           (unsigned)palette < TWINKLE_GPU_MAX_PALETTES &&
           gpu->pages[page].indices != NULL && gpu->palettes[palette] != NULL;
}

uint8_t *twinkle_gpu_palette_data(TwinkleGpu *gpu, int palette) {
    if (!gpu || (unsigned)palette >= TWINKLE_GPU_MAX_PALETTES) return NULL;
    return gpu->palettes[palette];
}

int twinkle_gpu_upload_clut_strip(TwinkleGpu *gpu, int palette, int x, int width,
                                const uint16_t *colors) {
    if (!gpu || !colors || (unsigned)palette >= TWINKLE_GPU_MAX_PALETTES) return 0;
    uint8_t *row = gpu->palettes[palette];
    if (!row || x < 0 || width <= 0 || x + width > 4096) return 0;
    memcpy(row + (size_t)x * 2u, colors, (size_t)width * 2u);
    return 1;
}

static int queue_sprite_packet(TwinkleGpu *gpu, int priority,
                               int x, int y, int w, int h,
                               TwinkleTexPage page, const uint8_t *clut,
                               int u, int v, uint32_t attr,
                               int r, int g, int b, int scale_x, int scale_y) {
    if (!gpu || !page.indices || !clut || scale_x <= 0 || scale_y <= 0) return 0;
    int width = w * scale_x / 4096;
    int height = h * scale_y / 4096;
    if (width <= 0 || height <= 0 || x >= TWINKLE_SCREEN_W || y >= TWINKLE_SCREEN_H ||
        x + width <= 0 || y + height <= 0 ||
        (attr >> 31) || (unsigned)priority >= TWINKLE_GPU_OT_LEVELS ||
        gpu->sprite_count >= TWINKLE_GPU_MAX_SPRITES) {
        return 0;
    }
    if (u < 0 || v < 0 || u + w > page.width || v + h > page.height) return 0;
    if (attr & 0x40u) {
        r = g = b = 128; /* PSX GPU raw-texture flag ignores modulation color. */
    }
    int idx = ++gpu->sprite_count;
    gpu->sprites[idx] = (SpritePacket){
        gpu->heads[priority], x, y, width, height, u, v, w, h, page, clut, attr, r, g, b,
        0, 0, 0, INT32_MAX
    };
    gpu->heads[priority] = encode_node(PRIM_SPRITE, idx);
    return idx;
}

void twinkle_gpu_queue_raw_sprite(TwinkleGpu *gpu, int priority,
                                int x, int y, int w, int h,
                                TwinkleTexPage page, const uint8_t *clut,
                                int u, int v, uint32_t attr,
                                int r, int g, int b, int scale_x, int scale_y) {
    queue_sprite_packet(gpu, priority, x, y, w, h, page, clut, u, v, attr,
                        r, g, b, scale_x, scale_y);
}

void twinkle_gpu_queue_sprite(TwinkleGpu *gpu, int priority,
                            int x, int y, int w, int h,
                            int page, int u, int v, int palette, int color,
                            uint32_t attr, int r, int g, int b,
                            int scale_x, int scale_y) {
    if (!twinkle_gpu_page_loaded(gpu, page, palette)) return;
    TwinkleTexPage src = gpu->pages[page];
    if (color < 0 || color + (src.packed4 ? 16 : 256) > 4096) return;
    twinkle_gpu_queue_raw_sprite(gpu, priority, x, y, w, h, src,
                               gpu->palettes[palette] + (size_t)color * 2u,
                               u, v, attr, r, g, b, scale_x, scale_y);
}

void twinkle_gpu_queue_tim_sprite(TwinkleGpu *gpu, int priority,
                                int slot, int x, int y, int w, int h,
                                int u, int v, uint32_t attr,
                                int r, int g, int b, int scale_x, int scale_y) {
    if (!gpu || (unsigned)slot >= TWINKLE_GPU_MAX_TIMS || !gpu->tims[slot].page.indices) return;
    twinkle_gpu_queue_raw_sprite(gpu, priority, x, y, w, h,
                               gpu->tims[slot].page, gpu->tims[slot].clut,
                               u, v, attr, r, g, b, scale_x, scale_y);
}

void twinkle_gpu_queue_tim_sprite_motion(TwinkleGpu *gpu, int priority,
                                         int slot, int x, int y, int w, int h,
                                         int u, int v, uint32_t attr,
                                         int r, int g, int b, int scale_x, int scale_y,
                                         const TwinkleSpriteMotion *motion) {
    if (!gpu || (unsigned)slot >= TWINKLE_GPU_MAX_TIMS || !gpu->tims[slot].page.indices) return;
    int idx = queue_sprite_packet(gpu, priority, x, y, w, h,
                                  gpu->tims[slot].page, gpu->tims[slot].clut,
                                  u, v, attr, r, g, b, scale_x, scale_y);
    if (idx && motion) {
        SpritePacket *s = &gpu->sprites[idx];
        s->moving = 1;
        s->y_frac = motion->y_frac & 0xffff;
        s->velocity = motion->velocity;
        s->limit = motion->limit;
    }
}

void twinkle_gpu_queue_font_string(TwinkleGpu *gpu, int priority,
                                   int x, int y, int glyph_size, int scale,
                                   int page, int palette, int color,
                                   int r, int g, int b, const char *text) {
    if (!gpu || !text || glyph_size <= 0) return;
    int sx = (scale > 0) ? scale : 4096;
    int step = glyph_size * sx / 4096;
    if (step < 1) step = 1;
    int cx = x;
    int cy = y;
    for (; *text; text++) {
        unsigned char ch = (unsigned char)*text;
        if (ch == '\n') {
            cx = x;
            cy += step;
            continue;
        }
        if (ch >= 0x20 && ch < 0x80) {
            int u = (ch & 0x0f) * glyph_size;
            int v = (ch >> 4) * glyph_size;
            twinkle_gpu_queue_sprite(gpu, priority, cx, cy, glyph_size, glyph_size,
                                     page, u, v, palette, color, 0,
                                     r, g, b, sx, sx);
        }
        cx += step;
    }
}

void twinkle_gpu_queue_line(TwinkleGpu *gpu, int priority,
                          int x0, int y0, int x1, int y1,
                          uint8_t r, uint8_t g, uint8_t b) {
    if (!gpu || (unsigned)priority >= TWINKLE_GPU_OT_LEVELS ||
        gpu->line_count >= TWINKLE_GPU_MAX_LINES) {
        return;
    }
    int idx = ++gpu->line_count;
    gpu->lines[idx] = (LinePacket){
        gpu->heads[priority], x0, y0, x1, y1, r, g, b
    };
    gpu->heads[priority] = encode_node(PRIM_LINE, idx);
}

void twinkle_gpu_queue_rect(TwinkleGpu *gpu, int priority,
                          int x, int y, int w, int h,
                          uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (!gpu || (unsigned)priority >= TWINKLE_GPU_OT_LEVELS ||
        w <= 0 || h <= 0 || gpu->rect_count >= MAX_RECTS) {
        return;
    }
    int idx = ++gpu->rect_count;
    gpu->rects[idx] = (RectPacket){
        gpu->heads[priority], x, y, x + w, y + h, r, g, b, a
    };
    gpu->heads[priority] = encode_node(PRIM_RECT, idx);
}

int twinkle_gpu_sprite_count(const TwinkleGpu *gpu) { return gpu ? gpu->sprite_count : 0; }
int twinkle_gpu_line_count(const TwinkleGpu *gpu) { return gpu ? gpu->line_count : 0; }
int twinkle_gpu_prim_count(const TwinkleGpu *gpu) {
    return gpu ? (gpu->sprite_count + gpu->line_count + gpu->rect_count) : 0;
}

static int psx_blend_channel(int c5, int light, int bg, int blend) {
    int value = ((c5 << 3) | (c5 >> 2)) * light / 128;
    if (value > 255) value = 255;
    bg &= 255;
    switch (blend) {
        case 0: return (value + bg) / 2;
        case 1: value += bg; break;
        case 2: return bg > value ? bg - value : 0;
        case 3: value = bg + value / 4; break;
        default: break;
    }
    return value > 255 ? 255 : value;
}

static int sprite_top_row(const SpritePacket *s, int scale, int phase) {
    if (!s->moving) return s->y * scale;
    int64_t top = (int64_t)s->y * 65536 + s->y_frac;
    int64_t moved = top + (int64_t)s->velocity * phase / 65536;
    if (moved > top && moved > s->limit) moved = top > s->limit ? top : s->limit;
    int64_t scaled = moved * scale;
    return (int)(scaled >= 0 ? scaled / 65536 : -((-scaled + 65535) / 65536));
}

static void blit_sprite(uint32_t *pixels, const SpritePacket *s, int scale, int phase) {
    int top = sprite_top_row(s, scale, phase);
    int rows = TWINKLE_SCREEN_H * scale;
    for (int yy = 0; yy < s->h * scale; yy++) {
        int row = top + yy;
        int y = yy / scale;
        if ((unsigned)row >= (unsigned)rows) continue;
        int sy = (s->h == s->source_h) ? y : (y * s->source_h / s->h);
        int v = s->v + ((s->attr & (1u << 22)) ? (s->source_h - 1 - sy) : sy);
        for (int x = 0; x < s->w; x++) {
            int col = s->x + x;
            if ((unsigned)col >= TWINKLE_SCREEN_W) continue;
            int sx = (s->w == s->source_w) ? x : (x * s->source_w / s->w);
            int u = s->u + ((s->attr & (1u << 23)) ? (s->source_w - 1 - sx) : sx);
            int index = v * s->page.width + u;
            int k = s->page.indices[index >> s->page.packed4];
            if (s->page.packed4) k = (k >> ((index & 1) * 4)) & 15;
            if (!k && s->page.width == 128) continue;
            int c = s->clut[2 * k] | (s->clut[2 * k + 1] << 8);
            if (!c) continue;
            int blend = ((c & 0x8000) && (s->attr & (1u << 30)))
                ? (int)((s->attr >> 28) & 3u)
                : -1;
            uint32_t *p = &pixels[row * TWINKLE_SCREEN_W + col];
            int r = psx_blend_channel(c & 31, s->r, (int)(*p >> 16), blend);
            int g = psx_blend_channel((c >> 5) & 31, s->g, (int)(*p >> 8), blend);
            int b = psx_blend_channel((c >> 10) & 31, s->b, (int)(*p), blend);
            *p = 0xff000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
        }
    }
}

static void draw_line(uint32_t *pixels, const LinePacket *l, int scale) {
    int dx = l->x1 - l->x0;
    int dy = l->y1 - l->y0;
    int len = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
    if (len == 0) len = 1;
    uint32_t color = 0xff000000u | ((uint32_t)l->r << 16) |
                     ((uint32_t)l->g << 8) | (uint32_t)l->b;
    for (int i = 0; i <= len; i++) {
        int x = l->x0 + i * dx / len;
        int y = l->y0 + i * dy / len;
        if ((unsigned)x < TWINKLE_SCREEN_W && (unsigned)y < TWINKLE_SCREEN_H) {
            for (int k = 0; k < scale; k++) {
                pixels[(y * scale + k) * TWINKLE_SCREEN_W + x] = color;
            }
        }
    }
}

static void draw_rect(uint32_t *pixels, const RectPacket *r, int scale) {
    int x0 = r->x0 < 0 ? 0 : r->x0;
    int y0 = (r->y0 < 0 ? 0 : r->y0) * scale;
    int x1 = r->x1 > TWINKLE_SCREEN_W ? TWINKLE_SCREEN_W : r->x1;
    int y1 = (r->y1 > TWINKLE_SCREEN_H ? TWINKLE_SCREEN_H : r->y1) * scale;
    for (int y = y0; y < y1; y++) {
        uint32_t *row = &pixels[y * TWINKLE_SCREEN_W];
        for (int x = x0; x < x1; x++) {
            if (r->a == 255) {
                row[x] = 0xff000000u | ((uint32_t)r->r << 16) | ((uint32_t)r->g << 8) | r->b;
            } else if (r->a > 0) {
                uint32_t bg = row[x];
                uint32_t inv = 255u - r->a;
                uint32_t nr = (r->r * r->a + ((bg >> 16) & 0xffu) * inv) / 255u;
                uint32_t ng = (r->g * r->a + ((bg >> 8) & 0xffu) * inv) / 255u;
                uint32_t nb = (r->b * r->a + (bg & 0xffu) * inv) / 255u;
                row[x] = 0xff000000u | (nr << 16) | (ng << 8) | nb;
            }
        }
    }
}

void twinkle_gpu_render_view(const TwinkleGpu *gpu, uint32_t *pixels, const TwinkleGpuView *view) {
    if (!pixels || !view) return;
    int scale = view->scale_y < 1 ? 1 : view->scale_y;
    if (scale > TWINKLE_GPU_MAX_SCALE) scale = TWINKLE_GPU_MAX_SCALE;
    int phase = view->phase;
    if (phase < -65536) phase = -65536;
    if (phase > 65536) phase = 65536;
    if (view->clear_bg) {
        memset(pixels, 0, (size_t)TWINKLE_SCREEN_W * TWINKLE_SCREEN_H * scale * sizeof(*pixels));
    }
    if (!gpu || !gpu->visible) return;

    int lo = view->min_priority < 0 ? 0 : view->min_priority;
    int hi = view->max_priority >= TWINKLE_GPU_OT_LEVELS ? TWINKLE_GPU_OT_LEVELS - 1 : view->max_priority;
    for (int p = hi; p >= lo; p--) {
        int node = gpu->heads[p];
        while (node) {
            int kind = node >> 16;
            int idx = node & 0xffff;
            if (kind == PRIM_SPRITE) {
                blit_sprite(pixels, &gpu->sprites[idx], scale, phase);
                node = gpu->sprites[idx].next;
            } else if (kind == PRIM_LINE) {
                draw_line(pixels, &gpu->lines[idx], scale);
                node = gpu->lines[idx].next;
            } else {
                draw_rect(pixels, &gpu->rects[idx], scale);
                node = gpu->rects[idx].next;
            }
        }
    }
}

void twinkle_gpu_render(const TwinkleGpu *gpu, uint32_t *pixels, int clear_bg) {
    const TwinkleGpuView view = { 1, 0, 0, TWINKLE_GPU_OT_LEVELS - 1, clear_bg };
    twinkle_gpu_render_view(gpu, pixels, &view);
}

int twinkle_gpu_save_bmp(const char *path, const uint32_t *pixels) {
    if (!path || !pixels) return 0;
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    uint32_t row_bytes = TWINKLE_SCREEN_W * 3u;
    uint32_t img_bytes = row_bytes * TWINKLE_SCREEN_H;
    uint32_t file_bytes = 54u + img_bytes;
    uint8_t hdr[54];
    memset(hdr, 0, sizeof(hdr));
    hdr[0] = 'B'; hdr[1] = 'M';
    hdr[2] = (uint8_t)(file_bytes & 0xffu);
    hdr[3] = (uint8_t)((file_bytes >> 8) & 0xffu);
    hdr[4] = (uint8_t)((file_bytes >> 16) & 0xffu);
    hdr[5] = (uint8_t)((file_bytes >> 24) & 0xffu);
    hdr[10] = 54;
    hdr[14] = 40;
    hdr[18] = (uint8_t)(TWINKLE_SCREEN_W & 0xffu);
    hdr[19] = (uint8_t)((TWINKLE_SCREEN_W >> 8) & 0xffu);
    hdr[22] = (uint8_t)(TWINKLE_SCREEN_H & 0xffu);
    hdr[23] = (uint8_t)((TWINKLE_SCREEN_H >> 8) & 0xffu);
    hdr[26] = 1;
    hdr[28] = 24;
    hdr[34] = (uint8_t)(img_bytes & 0xffu);
    hdr[35] = (uint8_t)((img_bytes >> 8) & 0xffu);
    hdr[36] = (uint8_t)((img_bytes >> 16) & 0xffu);
    hdr[37] = (uint8_t)((img_bytes >> 24) & 0xffu);
    if (fwrite(hdr, 1, sizeof(hdr), f) != sizeof(hdr)) {
        fclose(f);
        return 0;
    }
    uint8_t row[TWINKLE_SCREEN_W * 3];
    for (int y = TWINKLE_SCREEN_H - 1; y >= 0; y--) {
        const uint32_t *src = &pixels[y * TWINKLE_SCREEN_W];
        for (int x = 0; x < TWINKLE_SCREEN_W; x++) {
            uint32_t px = src[x];
            row[x * 3 + 0] = (uint8_t)(px & 0xffu);
            row[x * 3 + 1] = (uint8_t)((px >> 8) & 0xffu);
            row[x * 3 + 2] = (uint8_t)((px >> 16) & 0xffu);
        }
        if (fwrite(row, 1, sizeof(row), f) != sizeof(row)) {
            fclose(f);
            return 0;
        }
    }
    return fclose(f) == 0;
}
