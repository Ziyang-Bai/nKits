#ifndef NKITS_CANVAS_TEST_KEYS_H
#define NKITS_CANVAS_TEST_KEYS_H

#include "libndls.h"
#include <assert.h>

typedef struct {
    int id; /* Zero is a gap between presses. */
    unsigned ms;
} TestKey;

static const TestKey *test_keys;
static unsigned key_index, key_count, key_elapsed;
static bool key_down;

static void set_keys(const TestKey *keys, unsigned count) {
    assert(key_index == key_count);
    test_keys = keys;
    key_count = count;
    key_index = key_elapsed = 0;
    key_down = false;
}

bool test_key_pressed(t_key key) {
    assert(key_index < key_count);
    if (key.id != test_keys[key_index].id) return false;
    key_down = true;
    return true;
}

static void next_key(void) {
    ++key_index;
    key_elapsed = 0;
    key_down = false;
}

void wait_no_key_pressed(void) {
    if (key_down) next_key();
}

void msleep(unsigned milliseconds) {
    assert(milliseconds && key_index < key_count);
    assert(key_down || !test_keys[key_index].id);
    key_elapsed += milliseconds;
    if (key_elapsed >= test_keys[key_index].ms) next_key();
}

#endif
