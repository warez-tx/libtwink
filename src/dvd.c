#include "twink/dvd.h"

void twink_dvd_reset(TwinkDvd *dvd) {
    if (!dvd) return;
    dvd->program = 0;
    dvd->play_start_tick = -1;
    dvd->visible = 0;
}

void twink_dvd_seek(TwinkDvd *dvd, unsigned program) {
    if (!dvd || program == 0) return;
    dvd->program = program;
    dvd->play_start_tick = -1;
    dvd->visible = 0;
}

void twink_dvd_play(TwinkDvd *dvd, int current_tick) {
    if (!dvd || dvd->program == 0) return;
    dvd->play_start_tick = current_tick + 1;
}

void twink_dvd_stop(TwinkDvd *dvd) {
    twink_dvd_reset(dvd);
}

void twink_dvd_set_visible(TwinkDvd *dvd, int visible, int current_tick) {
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

int twink_dvd_frame(const TwinkDvd *dvd, int current_tick,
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
