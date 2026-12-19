#ifndef NCONFIG_CHARGE_H
#define NCONFIG_CHARGE_H

#include "battery_adc.h"

typedef enum { BEFORE, WAIT_CHECK, PAUSED, RESTORED, COMPLETE,
               LOST_USB, INVALID_ADC, CHANGED, TIMEOUT, CANCELLED } Phase;

typedef struct {
    unsigned count, mv[3];
} Window;

typedef struct {
    Phase phase;
    unsigned mode, usb, low, high;
    uint32_t batch;
    Window before, paused, restored;
} Test;

static inline unsigned median(const Window *w) {
    unsigned a = w->mv[0], b = w->mv[1], c = w->mv[2];
    if (a > b) { unsigned t = a; a = b; b = t; }
    return c < a ? a : c > b ? b : c;
}

static inline bool response(const Test *test) {
    /* Use the factory Battery Test's 50 mV reference on both edges. */
    unsigned limit = median(&test->paused) + 50;
    return test->phase == COMPLETE && median(&test->before) > limit &&
           median(&test->restored) > limit;
}

static inline Phase sample(Test *test, uint32_t batch, unsigned mode, unsigned usb,
                           bool enabled, unsigned mv, unsigned input) {
    if (!cell_voltage(mv) || !input) return INVALID_ADC;
    if (input <= 4100) return LOST_USB;
    if (!test->low || input < test->low) test->low = input;
    if (input > test->high) test->high = input;

    bool original = mode == test->mode && usb == test->usb && enabled;
    bool paused = mode == 6 && !enabled;
    if (test->phase == WAIT_CHECK && paused) {
        test->batch = batch;
        return PAUSED;
    }
    if (test->phase == PAUSED && original) {
        test->batch = batch;
        return test->paused.count >= 4 ? RESTORED : INVALID_ADC;
    }
    if (test->phase == PAUSED ? !paused : !original) return CHANGED;
    if (test->phase == WAIT_CHECK || batch == test->batch) return test->phase;
    test->batch = batch;
    Window *w = test->phase == BEFORE ? &test->before :
                test->phase == PAUSED ? &test->paused : &test->restored;
    /* Discard a conversion that may have straddled the change of state. */
    if (w->count) w->mv[(w->count - 1) % 3] = mv;
    ++w->count;
    if (w->count >= 4) {
        if (test->phase == BEFORE) return WAIT_CHECK;
        if (test->phase == RESTORED) return COMPLETE;
    }
    return test->phase;
}

#endif
