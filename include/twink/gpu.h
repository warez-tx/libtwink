#ifndef TWINK_GPU_H
#define TWINK_GPU_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    TWINK_SCREEN_W = 640,
    TWINK_SCREEN_H = 240,
    TWINK_GPU_MAX_PRIMS = 4096
};

typedef struct TwinkGpu TwinkGpu;

TwinkGpu *twink_gpu_create(void);
void twink_gpu_destroy(TwinkGpu *gpu);

void twink_gpu_begin_frame(TwinkGpu *gpu);
void twink_gpu_set_visible(TwinkGpu *gpu, int enabled);
int twink_gpu_is_visible(const TwinkGpu *gpu);

/* Queue a PSX-style LINE_F2 primitive sorted by ordering-table priority (higher = behind). */
void twink_gpu_queue_line(TwinkGpu *gpu, int priority,
                          int x0, int y0, int x1, int y1,
                          uint8_t r, uint8_t g, uint8_t b);

/* Queue a solid/translucent rectangle (e.g. screen wipes, note bars, HUD fills). */
void twink_gpu_queue_rect(TwinkGpu *gpu, int priority,
                          int x, int y, int w, int h,
                          uint8_t r, uint8_t g, uint8_t b, uint8_t a);

/* Rasterize queued primitives into a 640x240 ARGB8888 framebuffer.
 * `clear_bg` non-zero clears to opaque black first; 0 composites over existing video pixels. */
void twink_gpu_render(const TwinkGpu *gpu, uint32_t *pixels, int clear_bg);

int twink_gpu_prim_count(const TwinkGpu *gpu);

/* Write a 640x240 ARGB8888 framebuffer to a 24-bit uncompressed BMP file (no SDL required). */
int twink_gpu_save_bmp(const char *path, const uint32_t *pixels);

#ifdef __cplusplus
}
#endif

#endif /* TWINK_GPU_H */
