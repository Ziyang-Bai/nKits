#ifndef NKITS_REPEAT_H
#define NKITS_REPEAT_H

#include <stdbool.h>

typedef struct {
    int key;
    unsigned remaining;
} KeyRepeat;

static inline bool key_repeat(KeyRepeat *state, int key, bool repeatable, unsigned elapsed_ms) {
    if (key != state->key) {
        state->key = key;
        state->remaining = 400;
        return key != 0;
    }
    if (!key || !repeatable) return false;
    if (elapsed_ms < state->remaining) {
        state->remaining -= elapsed_ms;
        return false;
    }
    state->remaining = 80 - (elapsed_ms - state->remaining) % 80;
    return true;
}

#endif
