#ifndef TWINK_KEYBOARD_H
#define TWINK_KEYBOARD_H

#include <SDL3/SDL.h>
#include "twink/io.h"

/* Standard desktop keyboard layout for 1P/2P 7-key Bemani Twinkle cabinets. */
static inline uint32_t twink_cabinet_key(SDL_Scancode key) {
    static const SDL_Scancode panels[14] = {
        SDL_SCANCODE_Z, SDL_SCANCODE_S, SDL_SCANCODE_X, SDL_SCANCODE_D,
        SDL_SCANCODE_C, SDL_SCANCODE_F, SDL_SCANCODE_V,
        SDL_SCANCODE_B, SDL_SCANCODE_H, SDL_SCANCODE_N, SDL_SCANCODE_J,
        SDL_SCANCODE_M, SDL_SCANCODE_K, SDL_SCANCODE_COMMA
    };
    switch (key) {
        case SDL_SCANCODE_1: return TWINK_START_1P;
        case SDL_SCANCODE_2: return TWINK_START_2P;
        case SDL_SCANCODE_3: return TWINK_CREDIT;
        case SDL_SCANCODE_LEFT: return TWINK_WHEEL_LEFT;
        case SDL_SCANCODE_RIGHT: return TWINK_WHEEL_RIGHT;
        case SDL_SCANCODE_RETURN: return TWINK_CONFIRM_2P;
        case SDL_SCANCODE_R: return TWINK_RANDOM_OPT;
        case SDL_SCANCODE_A: return TWINK_VEFX;
        case SDL_SCANCODE_E: return TWINK_EFFECTOR;
        case SDL_SCANCODE_F1: return TWINK_TEST;
        case SDL_SCANCODE_F2: return TWINK_SERVICE;
        case SDL_SCANCODE_LSHIFT:
        case SDL_SCANCODE_RSHIFT: return TWINK_SCRATCH_1P;
        case SDL_SCANCODE_PERIOD: return TWINK_SCRATCH_2P;
        default: break;
    }
    for (unsigned i = 0; i < 14; i++) {
        if (key == panels[i]) {
            return 1u << i;
        }
    }
    return 0;
}

#endif /* TWINK_KEYBOARD_H */
