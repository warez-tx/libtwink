#include "twink/gpu.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    PRIM_LINE = 0,
    PRIM_RECT = 1
};

typedef struct {
    int type;
    int priority;
    int order;
    int x0, y0, x1, y1;
    uint8_t r, g, b, a;
} TwinkPrim;

struct TwinkGpu {
    TwinkPrim prims[TWINK_GPU_MAX_PRIMS];
    int count;
    int visible;
};

TwinkGpu *twink_gpu_create(void) {
    TwinkGpu *gpu = (TwinkGpu *)calloc(1, sizeof(*gpu));
    if (gpu) gpu->visible = 1;
    return gpu;
}

void twink_gpu_destroy(TwinkGpu *gpu) {
    free(gpu);
}

void twink_gpu_begin_frame(TwinkGpu *gpu) {
    if (!gpu) return;
    gpu->count = 0;
}

void twink_gpu_set_visible(TwinkGpu *gpu, int enabled) {
    if (gpu) gpu->visible = enabled ? 1 : 0;
}

int twink_gpu_is_visible(const TwinkGpu *gpu) {
    return gpu ? gpu->visible : 0;
}

void twink_gpu_queue_line(TwinkGpu *gpu, int priority,
                          int x0, int y0, int x1, int y1,
                          uint8_t r, uint8_t g, uint8_t b) {
    if (!gpu || gpu->count >= TWINK_GPU_MAX_PRIMS) return;
    gpu->prims[gpu->count] = (TwinkPrim){
        PRIM_LINE, priority, gpu->count, x0, y0, x1, y1, r, g, b, 255
    };
    gpu->count++;
}

void twink_gpu_queue_rect(TwinkGpu *gpu, int priority,
                          int x, int y, int w, int h,
                          uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (!gpu || gpu->count >= TWINK_GPU_MAX_PRIMS || w <= 0 || h <= 0) return;
    gpu->prims[gpu->count] = (TwinkPrim){
        PRIM_RECT, priority, gpu->count, x, y, x + w, y + h, r, g, b, a
    };
    gpu->count++;
}

int twink_gpu_prim_count(const TwinkGpu *gpu) {
    return gpu ? gpu->count : 0;
}

static int compare_prims(const void *a, const void *b) {
    const TwinkPrim *pa = (const TwinkPrim *)a;
    const TwinkPrim *pb = (const TwinkPrim *)b;
    /* Higher PSX OT priority draws behind lower priority. */
    if (pa->priority != pb->priority) return pb->priority - pa->priority;
    return pa->order - pb->order;
}

static void blend_pixel(uint32_t *dst, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (a == 255) {
        *dst = 0xff000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
        return;
    }
    if (a == 0) return;
    uint32_t bg = *dst;
    uint32_t br = (bg >> 16) & 0xffu;
    uint32_t bg_c = (bg >> 8) & 0xffu;
    uint32_t bb = bg & 0xffu;
    uint32_t inv = 255u - a;
    uint32_t nr = (r * a + br * inv) / 255u;
    uint32_t ng = (g * a + bg_c * inv) / 255u;
    uint32_t nb = (b * a + bb * inv) / 255u;
    *dst = 0xff000000u | (nr << 16) | (ng << 8) | nb;
}

static void draw_line(uint32_t *pixels, const TwinkPrim *p) {
    int x0 = p->x0, y0 = p->y0, x1 = p->x1, y1 = p->y1;
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        if (x0 >= 0 && x0 < TWINK_SCREEN_W && y0 >= 0 && y0 < TWINK_SCREEN_H) {
            blend_pixel(&pixels[y0 * TWINK_SCREEN_W + x0], p->r, p->g, p->b, p->a);
        }
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void draw_rect(uint32_t *pixels, const TwinkPrim *p) {
    int x0 = p->x0 < 0 ? 0 : p->x0;
    int y0 = p->y0 < 0 ? 0 : p->y0;
    int x1 = p->x1 > TWINK_SCREEN_W ? TWINK_SCREEN_W : p->x1;
    int y1 = p->y1 > TWINK_SCREEN_H ? TWINK_SCREEN_H : p->y1;
    for (int y = y0; y < y1; y++) {
        uint32_t *row = &pixels[y * TWINK_SCREEN_W];
        for (int x = x0; x < x1; x++) {
            blend_pixel(&row[x], p->r, p->g, p->b, p->a);
        }
    }
}

void twink_gpu_render(const TwinkGpu *gpu, uint32_t *pixels, int clear_bg) {
    if (!pixels) return;
    if (clear_bg) {
        for (int i = 0; i < TWINK_SCREEN_W * TWINK_SCREEN_H; i++) {
            pixels[i] = 0xff000000u;
        }
    }
    if (!gpu || !gpu->visible || gpu->count == 0) return;

    TwinkPrim sorted[TWINK_GPU_MAX_PRIMS];
    memcpy(sorted, gpu->prims, (size_t)gpu->count * sizeof(*sorted));
    qsort(sorted, (size_t)gpu->count, sizeof(*sorted), compare_prims);

    for (int i = 0; i < gpu->count; i++) {
        if (sorted[i].type == PRIM_LINE) {
            draw_line(pixels, &sorted[i]);
        } else {
            draw_rect(pixels, &sorted[i]);
        }
    }
}

int twink_gpu_save_bmp(const char *path, const uint32_t *pixels) {
    if (!path || !pixels) return 0;
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    uint32_t row_bytes = TWINK_SCREEN_W * 3u;
    uint32_t img_bytes = row_bytes * TWINK_SCREEN_H;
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
    hdr[18] = (uint8_t)(TWINK_SCREEN_W & 0xffu);
    hdr[19] = (uint8_t)((TWINK_SCREEN_W >> 8) & 0xffu);
    hdr[22] = (uint8_t)(TWINK_SCREEN_H & 0xffu);
    hdr[23] = (uint8_t)((TWINK_SCREEN_H >> 8) & 0xffu);
    hdr[26] = 1;
    hdr[28] = 24;
    if (fwrite(hdr, 1, sizeof(hdr), f) != sizeof(hdr)) {
        fclose(f);
        return 0;
    }
    uint8_t row[TWINK_SCREEN_W * 3];
    for (int y = TWINK_SCREEN_H - 1; y >= 0; y--) {
        const uint32_t *src = &pixels[y * TWINK_SCREEN_W];
        for (int x = 0; x < TWINK_SCREEN_W; x++) {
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
