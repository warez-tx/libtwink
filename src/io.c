#include "twinkle/io.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif

void twinkle_io_reset(TwinkleIoState *io) {
    if (!io) return;
    memset(io, 0, sizeof(*io));
    memset(io->marquee.columns, ' ', TWINKLE_MARQUEE_COLUMNS);
    io->marquee.columns[TWINKLE_MARQUEE_COLUMNS] = '\0';
}

int twinkle_io_panel_command(TwinkleIoState *io, uint16_t cmd) {
    if (!io) return 0;
    /* 0x1000 packets write the 9-column Twinklele 14-segment cabinet marquee LEDs. */
    if ((cmd & 0xf000u) == 0x1000u) {
        int col = (int)((cmd >> 8) & 0x0fu);
        char ch = (char)(cmd & 0xffu);
        if (col < TWINKLE_MARQUEE_COLUMNS) {
            io->marquee.columns[col] = ch ? ch : ' ';
        }
        return 1;
    }
    return 0;
}

void twinkle_io_update_input(TwinkleIoState *io, uint32_t keys, int tt_delta_1p, int tt_delta_2p) {
    if (!io) return;
    io->prev_keys = io->held_keys;
    io->held_keys = keys;
    io->edge_keys = keys & ~io->prev_keys;
    io->turntable_pos[0] = (uint8_t)(io->turntable_pos[0] + tt_delta_1p);
    io->turntable_pos[1] = (uint8_t)(io->turntable_pos[1] + tt_delta_2p);
}

int twinkle_backup_load(const char *path, void *buf, size_t size, int *loaded_out) {
    if (loaded_out) *loaded_out = 0;
    if (!path || !buf || !size) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) {
        return errno == ENOENT ? 1 : 0;
    }
    size_t n = fread(buf, 1, size, f);
    int extra = fgetc(f);
    int err = ferror(f);
    fclose(f);
    if (err || n != size || extra != EOF) {
        return 0;
    }
    if (loaded_out) *loaded_out = 1;
    return 1;
}

int twinkle_backup_save(const char *path, const void *buf, size_t size) {
    if (!path || !buf || !size) return 0;
    char tmp[4096];
    int len = snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    if (len <= 0 || (size_t)len >= sizeof(tmp)) return 0;
    FILE *f = fopen(tmp, "wb");
    if (!f) return 0;
    int ok = fwrite(buf, 1, size, f) == size;
    if (fclose(f) != 0 || !ok) {
        remove(tmp);
        return 0;
    }
#ifdef _WIN32
    if (!MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING)) {
        remove(tmp);
        return 0;
    }
#else
    if (rename(tmp, path) != 0) {
        remove(tmp);
        return 0;
    }
#endif
    return 1;
}
