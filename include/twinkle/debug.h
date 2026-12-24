#ifndef TWINKLE_DEBUG_H
#define TWINKLE_DEBUG_H

#include <stddef.h>

typedef enum TwinkleDebugKind {
    TWINKLE_DEBUG_STRUCT,
    TWINKLE_DEBUG_ARRAY,
    TWINKLE_DEBUG_SIGNED,
    TWINKLE_DEBUG_UNSIGNED,
    TWINKLE_DEBUG_POINTER
} TwinkleDebugKind;

/* Native layout, not PSX addresses. A struct has count named children with
 * relative offsets. An array has count elements and one element descriptor. */
typedef struct TwinkleDebugField {
    const char *name;
    const char *type;
    size_t offset;
    size_t size;
    TwinkleDebugKind kind;
    size_t count;
    const struct TwinkleDebugField *children;
} TwinkleDebugField;

#endif
