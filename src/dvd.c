#include "twinkle/dvd.h"

void twinkle_dvd_reset(TwinkleDvd *dvd) {
    if (!dvd) return;
    dvd->program = 0;
    dvd->play_start_tick = -1;
    dvd->visible = 0;
    dvd->last_tick = -1;
    dvd->clock_regressions = 0;
}

void twinkle_dvd_seek(TwinkleDvd *dvd, unsigned program) {
    if (!dvd || program == 0) return;
    dvd->program = program;
    dvd->play_start_tick = -1;
    dvd->visible = 0;
    dvd->last_tick = -1;
}

void twinkle_dvd_play(TwinkleDvd *dvd, int current_tick) {
    if (!dvd || dvd->program == 0) return;
    dvd->play_start_tick = current_tick + 1;
}

void twinkle_dvd_stop(TwinkleDvd *dvd) {
    twinkle_dvd_reset(dvd);
}

void twinkle_dvd_set_visible(TwinkleDvd *dvd, int visible, int current_tick) {
    if (!dvd) return;
    if (visible) {
        if (dvd->program == 0) return;
        dvd->visible = 1;
        if (dvd->play_start_tick < 0)
            dvd->play_start_tick = current_tick + 1;
    } else {
        dvd->visible = 0;
    }
}

int twinkle_dvd_frame(const TwinkleDvd *dvd, int current_tick,
                    unsigned *program_out, int *age_out) {
    if (dvd && dvd->visible && dvd->play_start_tick >= 0 && dvd->program > 0) {
        int age = current_tick - dvd->play_start_tick;
        if (age < 0) age = 0;
        if (program_out) *program_out = dvd->program;
        if (age_out) *age_out = age;
        return 1;
    }
    if (program_out) *program_out = 0;
    if (age_out) *age_out = 0;
    return 0;
}

int twinkle_dvd_frame_checked(TwinkleDvd *dvd, int current_tick,
                              unsigned *program_out, int *age_out) {
    if (dvd) {
        if (dvd->last_tick >= 0 && current_tick < dvd->last_tick) {
            dvd->clock_regressions++;
        }
        dvd->last_tick = current_tick;
    }
    return twinkle_dvd_frame(dvd, current_tick, program_out, age_out);
}
