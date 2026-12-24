#ifndef TWINKLE_DEBUG_H
#define TWINKLE_DEBUG_H

#include <stddef.h>
#include <stdint.h>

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
    /* Optional scalar label. root is the displayed state (possibly frozen).
     * Return NULL for unknown values to keep the numeric display. */
    const char *(*label)(const void *root, int64_t value);
} TwinkleDebugField;

#endif
