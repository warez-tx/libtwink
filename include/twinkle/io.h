#ifndef TWINKLE_IO_H
#define TWINKLE_IO_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Standard Bemani Twinklele cabinet input bitmask shared across IIDX Styles. */
enum {
    TWINKLE_KEY_1P_1    = 1u << 0,
    TWINKLE_KEY_1P_2    = 1u << 1,
    TWINKLE_KEY_1P_3    = 1u << 2,
    TWINKLE_KEY_1P_4    = 1u << 3,
    TWINKLE_KEY_1P_5    = 1u << 4,
    TWINKLE_KEY_1P_6    = 1u << 5,
    TWINKLE_KEY_1P_7    = 1u << 6,
    TWINKLE_KEY_2P_1    = 1u << 7,
    TWINKLE_KEY_2P_2    = 1u << 8,
    TWINKLE_KEY_2P_3    = 1u << 9,
    TWINKLE_KEY_2P_4    = 1u << 10,
    TWINKLE_KEY_2P_5    = 1u << 11,
    TWINKLE_KEY_2P_6    = 1u << 12,
    TWINKLE_KEY_2P_7    = 1u << 13,
    TWINKLE_START_1P    = 1u << 16,
    TWINKLE_START_2P    = 1u << 17,
    TWINKLE_VEFX        = 1u << 18,
    TWINKLE_EFFECTOR    = 1u << 19,
    TWINKLE_CREDIT      = 1u << 20,
    TWINKLE_TEST        = 1u << 21,
    TWINKLE_SERVICE     = 1u << 22,
    TWINKLE_WHEEL_LEFT  = 1u << 24,
    TWINKLE_WHEEL_RIGHT = 1u << 25,
    TWINKLE_CONFIRM_2P  = 1u << 26,
    TWINKLE_RANDOM_OPT  = 1u << 27,
    TWINKLE_SCRATCH_1P  = 1u << 28,
    TWINKLE_SCRATCH_2P  = 1u << 29
};

enum {
    TWINKLE_MARQUEE_COLUMNS = 9
};

/* 9-column 14-segment Twinkle cabinet LED output, plus a NUL terminator. */
typedef char TwinkleMarqueeColumns[TWINKLE_MARQUEE_COLUMNS + 1];

/* Cabinet lamp & turntable state. */
typedef struct TwinkleIoState {
    TwinkleMarqueeColumns marqueeColumns;
    uint32_t held_keys;
    uint32_t prev_keys;
    uint32_t edge_keys;
    uint16_t key_lamps;
    uint8_t panel_lamps;
    uint8_t turntable_pos[2];
} TwinkleIoState;

#define TWINKLE_IO_MARQUEE_TEXT(io) ((io)->marqueeColumns)

void twinkle_io_reset(TwinkleIoState *io);

/* Decode a 16-bit panel IO command.
 * Packets matching (cmd & 0xF000) == 0x1000 update the 9-column cabinet marquee LEDs
 * and return 1; other packets return 0. */
int twinkle_io_panel_command(TwinkleIoState *io, uint16_t cmd);

/* Update held/edge input state and advance turntable encoders for one frame. */
void twinkle_io_update_input(TwinkleIoState *io, uint32_t keys, int tt_delta_1p, int tt_delta_2p);

/* Atomic backup RAM / EEPROM persistence helpers.
 * twinkle_backup_load() returns 1 on load or missing file (setting *loaded_out = 0 if missing),
 * and 0 on I/O or size mismatch error.
 * twinkle_backup_save() writes via a temp file + rename and returns 1 on success. */
int twinkle_backup_load(const char *path, void *buf, size_t size, int *loaded_out);
int twinkle_backup_save(const char *path, const void *buf, size_t size);

#ifdef __cplusplus
}
#endif

#endif /* TWINKLE_IO_H */
