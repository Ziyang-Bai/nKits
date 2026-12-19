#include "touch_rate.h"
#include "settings.h"

#include "common/resident.h"

#define RATE_KEY "fast_touchpad"

enum { NORMAL_TICKS = 6, FAST_TICKS = 3 };

/* CX II / CX II CAS 6.4.0.74: the touch task reloads the TOUCH_M repeat
   period from option 7 between gestures. Leave the initial delay alone. */
static volatile uint32_t *period;
static volatile uint16_t *option;

static bool bind_native(void) {
    uint32_t marker = *(const uint32_t *)0x10000020;
    if (marker != 0x1042aee0 && marker != 0x10429ec0) return false;
    uintptr_t touch = *(const uint32_t *)0x1001d5c4;
    uintptr_t options = *(const uint32_t *)0x1001eaa0;
    if ((touch & 3) || touch < 0x10000000 || touch > 0x14000000 - 0x280 ||
        *(const uint32_t *)0x1001d210 != 0xe594301c || /* ldr r3, [r4, #0x1c] */
        *(const uint32_t *)0x1001d5f4 != touch + 0x23c ||
        *(const uint32_t *)(touch + 0x23c + 0x18) != 0x1001e408 ||
        (options & 1) || options < 0x10000000 || options > 0x14000000 - 16 ||
        *(const uint32_t *)0x1001ea68 != 0xe1dc00be || /* ldrh r0, [ip, #14] */
        *(const uint32_t *)0x1001e820 != options) return false;
    period = (void *)(touch + 0x1c);
    option = (volatile uint16_t *)options + 7;
    return *period == *option && (*period == NORMAL_TICKS || *period == FAST_TICKS);
}

bool touch_rate_enabled(void) {
    return bind_native() && *period == FAST_TICKS;
}

static bool set_rate(bool enabled, bool save, const char **error) {
    if (!bind_native()) {
        *error = "Touchpad report rate unsupported";
        return false;
    }
    if (save && !settings_flag(RATE_KEY, &enabled, true, error)) return false;
    unsigned mask = resident_lock();
    *option = *period = enabled ? FAST_TICKS : NORMAL_TICKS;
    resident_unlock(mask);
    return true;
}

bool touch_rate_init(const char **error) {
    bool enabled = false;
    *error = NULL;
    if (!settings_flag(RATE_KEY, &enabled, false, error)) return false;
    return !enabled || set_rate(true, false, error);
}

bool touch_rate_set_enabled(bool enabled, const char **error) {
    *error = NULL;
    return set_rate(enabled, true, error);
}
