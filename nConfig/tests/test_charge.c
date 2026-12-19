#include "../tools/charge.h"
#include <assert.h>
#include <stdio.h>

static void cycle(unsigned mode, unsigned before, unsigned after, bool expected) {
    Test t = {.mode = mode, .usb = 2};
    for (unsigned i = 1; i <= 4; ++i) {
        t.phase = sample(&t, i, mode, 2, true, before, 4850);
        assert(sample(&t, i, mode, 2, true, 4100, 4850) == t.phase);
    }
    assert(t.phase == WAIT_CHECK && median(&t.before) == before);
    t.phase = sample(&t, 5, 6, 2, false, before, 4900);
    assert(t.phase == PAUSED);
    for (unsigned i = 6; i <= 12; ++i) {
        t.phase = sample(&t, i, 6, 2, false, i == 11 ? 4100 : 3790, 4900);
        assert(t.phase == PAUSED);
        if (i < 9) assert(sample(&t, i, mode, 2, true, after, 4850) == INVALID_ADC);
    }
    t.phase = sample(&t, 13, mode, 2, true, 3790, 4842);
    assert(t.phase == RESTORED);
    for (unsigned i = 14; i <= 17; ++i)
        t.phase = sample(&t, i, mode, 2, true, after, 4842);
    assert(t.phase == COMPLETE && t.low == 4842 && t.high == 4900);
    assert(median(&t.paused) == 3790 && median(&t.restored) == after);
    assert(response(&t) == expected);
}

int main(void) {
    cycle(2, 3792, 3794, false);
    cycle(3, 3841, 3841, true);
    cycle(2, 3840, 3850, false);
    cycle(2, 3850, 3840, false);
    Test t = {.phase = WAIT_CHECK, .mode = 2, .usb = 2};
    assert(sample(&t, 1, 2, 2, true, 0, 4800) == INVALID_ADC);
    assert(sample(&t, 2, 2, 2, true, 3800, 4100) == LOST_USB);
    assert(sample(&t, 3, 6, 2, true, 3800, 4800) == CHANGED);
    assert(sample(&t, 4, 2, 2, false, 3800, 4800) == CHANGED);
    t.phase = PAUSED;
    assert(sample(&t, 5, 3, 2, true, 3800, 4800) == CHANGED);
    assert(sample(&t, 6, 2, 1, true, 3800, 4800) == CHANGED);
    puts("Charge diagnostic tests passed");
    return 0;
}
