#ifndef TWINK_GPU_H
#define TWINK_GPU_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    TWINK_SCREEN_W = 640,
    TWINK_SCREEN_H = 240,
    TWINK_GPU_OT_LEVELS = 256,
    TWINK_GPU_MAX_PAGES = 4096,
    TWINK_GPU_MAX_PALETTES = 128,
    TWINK_GPU_MAX_TIMS = 8,
    TWINK_GPU_MAX_SPRITES = 2048,
    TWINK_GPU_MAX_LINES = 4096
};

typedef struct TwinkTexPage {
    const uint8_t *indices;
    int width;
    int height;
    int packed4; /* 1 = 4bpp packed (2 pixels/byte, low nibble first), 0 = 8bpp */
} TwinkTexPage;

typedef struct TwinkGpu TwinkGpu;

TwinkGpu *twink_gpu_create(void);
void twink_gpu_destroy(TwinkGpu *gpu);

/* Frame lifecycle & visibility. */
void twink_gpu_begin_frame(TwinkGpu *gpu);
void twink_gpu_set_visible(TwinkGpu *gpu, int enabled);
int twink_gpu_is_visible(const TwinkGpu *gpu);

/* MGP archive ("MG\0\1" ... "_DATAEND_MGPACK_") & TIM texture loading.
 * Buffer pointers passed to parse functions must outlive the TwinkGpu or be
 * loaded via the *_file helpers which manage their own buffers. */
int twink_gpu_parse_mgp(TwinkGpu *gpu, uint8_t *data, size_t size, int is_palette_archive);
int twink_gpu_load_mgp_file(TwinkGpu *gpu, const char *path, int is_palette_archive);
int twink_gpu_parse_tim(TwinkGpu *gpu, int slot, const uint8_t *data, size_t size);
int twink_gpu_load_tim_file(TwinkGpu *gpu, int slot, const char *path);

int twink_gpu_page_loaded(const TwinkGpu *gpu, int page, int palette);
uint8_t *twink_gpu_palette_data(TwinkGpu *gpu, int palette);
int twink_gpu_upload_clut_strip(TwinkGpu *gpu, int palette, int x, int width,
                                const uint16_t *colors);

/* Ordering-table primitive submission (PSX OT LIFO order within equal priority). */
void twink_gpu_queue_raw_sprite(TwinkGpu *gpu, int priority,
                                int x, int y, int w, int h,
                                TwinkTexPage page, const uint8_t *clut,
                                int u, int v, uint32_t attr,
                                int r, int g, int b, int scale_x, int scale_y);

void twink_gpu_queue_sprite(TwinkGpu *gpu, int priority,
                            int x, int y, int w, int h,
                            int page, int u, int v, int palette, int color,
                            uint32_t attr, int r, int g, int b,
                            int scale_x, int scale_y);

void twink_gpu_queue_tim_sprite(TwinkGpu *gpu, int priority,
                                int slot, int x, int y, int w, int h,
                                int u, int v, uint32_t attr,
                                int r, int g, int b, int scale_x, int scale_y);

void twink_gpu_queue_line(TwinkGpu *gpu, int priority,
                          int x0, int y0, int x1, int y1,
                          uint8_t r, uint8_t g, uint8_t b);

void twink_gpu_queue_rect(TwinkGpu *gpu, int priority,
                          int x, int y, int w, int h,
                          uint8_t r, uint8_t g, uint8_t b, uint8_t a);

/* Rasterize queued OT primitives to a 640x240 ARGB8888 framebuffer. */
void twink_gpu_render(const TwinkGpu *gpu, uint32_t *pixels, int clear_bg);

int twink_gpu_sprite_count(const TwinkGpu *gpu);
int twink_gpu_line_count(const TwinkGpu *gpu);
int twink_gpu_prim_count(const TwinkGpu *gpu);

/* Save a 640x240 ARGB8888 framebuffer as a 24-bit uncompressed BMP. */
int twink_gpu_save_bmp(const char *path, const uint32_t *pixels);

#ifdef __cplusplus
}
#endif

#endif /* TWINK_GPU_H */
