#ifndef TWINKLE_GPU_H
#define TWINKLE_GPU_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    TWINKLE_SCREEN_W = 640,
    TWINKLE_SCREEN_H = 240,
    TWINKLE_GPU_OT_LEVELS = 256,
    TWINKLE_GPU_MAX_PAGES = 4096,
    TWINKLE_GPU_MAX_PALETTES = 128,
    TWINKLE_GPU_MAX_TIMS = 8,
    TWINKLE_GPU_MAX_SPRITES = 2048,
    TWINKLE_GPU_MAX_LINES = 4096,
    TWINKLE_GPU_MAX_SCALE = 8
};

typedef struct TwinkleTexPage {
    const uint8_t *indices;
    int width;
    int height;
    int packed4; /* 1 = 4bpp packed (2 pixels/byte, low nibble first), 0 = 8bpp */
} TwinkleTexPage;

typedef struct TwinkleGpu TwinkleGpu;

/* Vertical motion for a sprite queued once per game tick. All values are
 * 16.16 fixed point: y_frac is the fraction below the queued integer y,
 * velocity is the top-edge movement per tick (positive is down) and limit is
 * the lowest top edge reached while moving forward (INT32_MAX for none). */
typedef struct TwinkleSpriteMotion {
    int y_frac;
    int velocity;
    int limit;
} TwinkleSpriteMotion;

/* Render options: scale_y output rows per PSX line (1..TWINKLE_GPU_MAX_SCALE),
 * phase is the 16.16 fraction of a tick applied to moving sprites
 * (-65536..65536), and only primitives in [min_priority, max_priority] draw. */
typedef struct TwinkleGpuView {
    int scale_y;
    int phase;
    int min_priority;
    int max_priority;
    int clear_bg;
} TwinkleGpuView;

TwinkleGpu *twinkle_gpu_create(void);
void twinkle_gpu_destroy(TwinkleGpu *gpu);

/* Frame lifecycle & visibility. */
void twinkle_gpu_begin_frame(TwinkleGpu *gpu);
void twinkle_gpu_set_visible(TwinkleGpu *gpu, int enabled);
int twinkle_gpu_is_visible(const TwinkleGpu *gpu);

/* MGP archive ("MG\0\1" ... "_DATAEND_MGPACK_") & TIM texture loading.
 * Buffer pointers passed to parse functions must outlive the TwinkleGpu or be
 * loaded via the *_file helpers which manage their own buffers. */
int twinkle_gpu_parse_mgp(TwinkleGpu *gpu, uint8_t *data, size_t size, int is_palette_archive);
int twinkle_gpu_load_mgp_file(TwinkleGpu *gpu, const char *path, int is_palette_archive);
int twinkle_gpu_parse_tim(TwinkleGpu *gpu, int slot, const uint8_t *data, size_t size);
int twinkle_gpu_load_tim_file(TwinkleGpu *gpu, int slot, const char *path);

int twinkle_gpu_page_loaded(const TwinkleGpu *gpu, int page, int palette);
uint8_t *twinkle_gpu_palette_data(TwinkleGpu *gpu, int palette);
int twinkle_gpu_upload_clut_strip(TwinkleGpu *gpu, int palette, int x, int width,
                                const uint16_t *colors);

/* Ordering-table primitive submission (PSX OT LIFO order within equal priority). */
void twinkle_gpu_queue_raw_sprite(TwinkleGpu *gpu, int priority,
                                int x, int y, int w, int h,
                                TwinkleTexPage page, const uint8_t *clut,
                                int u, int v, uint32_t attr,
                                int r, int g, int b, int scale_x, int scale_y);

void twinkle_gpu_queue_sprite(TwinkleGpu *gpu, int priority,
                            int x, int y, int w, int h,
                            int page, int u, int v, int palette, int color,
                            uint32_t attr, int r, int g, int b,
                            int scale_x, int scale_y);

void twinkle_gpu_queue_tim_sprite(TwinkleGpu *gpu, int priority,
                                int slot, int x, int y, int w, int h,
                                int u, int v, uint32_t attr,
                                int r, int g, int b, int scale_x, int scale_y);

/* twinkle_gpu_queue_tim_sprite with a sub-line position and per-tick motion,
 * used only by twinkle_gpu_render_view. A NULL motion queues a still sprite. */
void twinkle_gpu_queue_tim_sprite_motion(TwinkleGpu *gpu, int priority,
                                         int slot, int x, int y, int w, int h,
                                         int u, int v, uint32_t attr,
                                         int r, int g, int b, int scale_x, int scale_y,
                                         const TwinkleSpriteMotion *motion);

/* Queue a 16-column ASCII (0x20..0x7F, with '\n' wrapping) bitmap font string
 * at an explicit OT priority and RGB brightness (128 = 1.0x retail PsyQ). */
void twinkle_gpu_queue_font_string(TwinkleGpu *gpu, int priority,
                                   int x, int y, int glyph_size, int scale,
                                   int page, int palette, int color,
                                   int r, int g, int b, const char *text);

void twinkle_gpu_queue_line(TwinkleGpu *gpu, int priority,
                          int x0, int y0, int x1, int y1,
                          uint8_t r, uint8_t g, uint8_t b);

void twinkle_gpu_queue_rect(TwinkleGpu *gpu, int priority,
                          int x, int y, int w, int h,
                          uint8_t r, uint8_t g, uint8_t b, uint8_t a);

/* Rasterize queued OT primitives to a 640x240 ARGB8888 framebuffer. */
void twinkle_gpu_render(const TwinkleGpu *gpu, uint32_t *pixels, int clear_bg);

/* Rasterize one priority range to a 640x(240*scale_y) ARGB8888 framebuffer.
 * Still primitives repeat each PSX line scale_y times; moving sprites are
 * placed at their sub-line position advanced by phase ticks. */
void twinkle_gpu_render_view(const TwinkleGpu *gpu, uint32_t *pixels, const TwinkleGpuView *view);

int twinkle_gpu_sprite_count(const TwinkleGpu *gpu);
int twinkle_gpu_line_count(const TwinkleGpu *gpu);
int twinkle_gpu_prim_count(const TwinkleGpu *gpu);

/* Save a 640x240 ARGB8888 framebuffer as a 24-bit uncompressed BMP. */
int twinkle_gpu_save_bmp(const char *path, const uint32_t *pixels);

#ifdef __cplusplus
}
#endif

#endif /* TWINKLE_GPU_H */
