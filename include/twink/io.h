#ifndef TWINK_IO_H
#define TWINK_IO_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Standard Bemani Twinkle cabinet input bitmask shared across IIDX Styles. */
enum {
    TWINK_KEY_1P_1    = 1u << 0,
    TWINK_KEY_1P_2    = 1u << 1,
    TWINK_KEY_1P_3    = 1u << 2,
    TWINK_KEY_1P_4    = 1u << 3,
    TWINK_KEY_1P_5    = 1u << 4,
    TWINK_KEY_1P_6    = 1u << 5,
    TWINK_KEY_1P_7    = 1u << 6,
    TWINK_KEY_2P_1    = 1u << 7,
    TWINK_KEY_2P_2    = 1u << 8,
    TWINK_KEY_2P_3    = 1u << 9,
    TWINK_KEY_2P_4    = 1u << 10,
    TWINK_KEY_2P_5    = 1u << 11,
    TWINK_KEY_2P_6    = 1u << 12,
    TWINK_KEY_2P_7    = 1u << 13,
    TWINK_START_1P    = 1u << 16,
    TWINK_START_2P    = 1u << 17,
    TWINK_VEFX        = 1u << 18,
    TWINK_EFFECTOR    = 1u << 19,
    TWINK_CREDIT      = 1u << 20,
    TWINK_TEST        = 1u << 21,
    TWINK_SERVICE     = 1u << 22,
    TWINK_WHEEL_LEFT  = 1u << 24,
    TWINK_WHEEL_RIGHT = 1u << 25,
    TWINK_CONFIRM_2P  = 1u << 26,
    TWINK_RANDOM_OPT  = 1u << 27,
    TWINK_SCRATCH_1P  = 1u << 28,
    TWINK_SCRATCH_2P  = 1u << 29
};

enum {
    TWINK_MARQUEE_COLUMNS = 9
};

/* 9-column 14-segment Twinkle cabinet LED marquee state. */
typedef struct TwinkMarquee {
    char columns[TWINK_MARQUEE_COLUMNS + 1];
} TwinkMarquee;

/* Cabinet lamp & turntable state. */
typedef struct TwinkIoState {
    TwinkMarquee marquee;
    uint32_t held_keys;
    uint32_t prev_keys;
    uint32_t edge_keys;
    uint16_t key_lamps;
    uint8_t panel_lamps;
    uint8_t turntable_pos[2];
} TwinkIoState;

void twink_io_reset(TwinkIoState *io);

/* Decode a 16-bit panel IO command.
 * Packets matching (cmd & 0xF000) == 0x1000 update the 9-column cabinet marquee LEDs
 * and return 1; other packets return 0. */
int twink_io_panel_command(TwinkIoState *io, uint16_t cmd);

/* Update held/edge input state and advance turntable encoders for one frame. */
void twink_io_update_input(TwinkIoState *io, uint32_t keys, int tt_delta_1p, int tt_delta_2p);

/* Atomic backup RAM / EEPROM persistence helpers.
 * twink_backup_load() returns 1 on load or missing file (setting *loaded_out = 0 if missing),
 * and 0 on I/O or size mismatch error.
 * twink_backup_save() writes via a temp file + rename and returns 1 on success. */
int twink_backup_load(const char *path, void *buf, size_t size, int *loaded_out);
int twink_backup_save(const char *path, const void *buf, size_t size);

#ifdef __cplusplus
}
#endif

#endif /* TWINK_IO_H */
