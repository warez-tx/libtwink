#ifndef TWINKLE_KEYBOARD_H
#define TWINKLE_KEYBOARD_H

#include <SDL3/SDL.h>
#include "twinkle/io.h"

/* Standard desktop keyboard layout for 1P/2P 7-key Bemani Twinklele cabinets. */
static inline uint32_t twinkle_cabinet_key(SDL_Scancode key) {
    static const SDL_Scancode panels[14] = {
        SDL_SCANCODE_Z, SDL_SCANCODE_S, SDL_SCANCODE_X, SDL_SCANCODE_D,
        SDL_SCANCODE_C, SDL_SCANCODE_F, SDL_SCANCODE_V,
        SDL_SCANCODE_B, SDL_SCANCODE_H, SDL_SCANCODE_N, SDL_SCANCODE_J,
        SDL_SCANCODE_M, SDL_SCANCODE_K, SDL_SCANCODE_COMMA
    };
    switch (key) {
        case SDL_SCANCODE_1: return TWINKLE_START_1P;
        case SDL_SCANCODE_2: return TWINKLE_START_2P;
        case SDL_SCANCODE_3: return TWINKLE_CREDIT;
        case SDL_SCANCODE_LEFT: return TWINKLE_WHEEL_LEFT;
        case SDL_SCANCODE_RIGHT: return TWINKLE_WHEEL_RIGHT;
        case SDL_SCANCODE_RETURN: return TWINKLE_CONFIRM_2P;
        case SDL_SCANCODE_R: return TWINKLE_RANDOM_OPT;
        case SDL_SCANCODE_A: return TWINKLE_VEFX;
        case SDL_SCANCODE_E: return TWINKLE_EFFECTOR;
        case SDL_SCANCODE_F1: return TWINKLE_TEST;
        case SDL_SCANCODE_F2: return TWINKLE_SERVICE;
        case SDL_SCANCODE_LSHIFT:
        case SDL_SCANCODE_RSHIFT: return TWINKLE_SCRATCH_1P;
        case SDL_SCANCODE_PERIOD: return TWINKLE_SCRATCH_2P;
        default: break;
    }
    for (unsigned i = 0; i < 14; i++) {
        if (key == panels[i]) {
            return 1u << i;
        }
    }
    return 0;
}

#endif /* TWINKLE_KEYBOARD_H */
