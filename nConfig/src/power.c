#include "power.h"
#include "settings.h"
#include "common/resident.h"
#include "common/settings_menu.h"
#include "resident_build.h"

#include <libndls.h>
#include <stdio.h>
#include <string.h>

#define POWER_ID 0x6e435057u
#define POWER_KEY "power_off_menu"

typedef struct {
    SettingsMenu menu;
    void (*action)(void *, unsigned, unsigned);
    void (*send)(struct s_ns_event *, unsigned short, BOOL, BOOL);
    void (*set_mode)(unsigned char);
    const volatile unsigned char *mode;
    const volatile uint32_t *phase;
    unsigned char previous_mode;
    bool pending, observed;
    bool enabled;
    char issue[160];
} Power;

static Power storage, *state;
static bool retained;
static char last_error[FILENAME_MAX + 160];

static bool ram_range(uintptr_t address, size_t size) {
    return !(address & 3) && address >= 0x10000000u && address < 0x14000000u &&
        size <= 0x14000000u - address;
}

static const uint32_t *literal(const uint32_t *instruction, unsigned reg) {
    if ((*instruction & 0xfffff000u) != (0xe59f0000u | reg << 12)) return NULL;
    uintptr_t address = (uintptr_t)instruction + 8 + (*instruction & 0xfffu);
    return ram_range(address, 4) ? (const uint32_t *)address : NULL;
}

static const uint32_t *branch(const uint32_t *instruction) {
    if ((*instruction & 0xff000000u) != 0xeb000000u) return NULL;
    uintptr_t address = (uintptr_t)instruction + 8 + ((int32_t)(*instruction << 8) >> 6);
    return ram_range(address, 56) ? (const uint32_t *)address : NULL;
}

static bool bind_native(Power *power) {
    const uint32_t *end = (const uint32_t *)0x11000000u;
    for (const uint32_t *p = (const uint32_t *)0x10000000u; p + 8 < end; ++p) {
        if (p[0] != 0xe59f3004u || p[1] != 0xe5c30000u || p[2] != 0xe12fff1eu ||
            p[4] != 0xe59f3004u || p[5] != 0xe5d30000u || p[6] != 0xe12fff1eu ||
            p[3] != p[7] || !ram_range(p[3], 4)) continue;
        /* Qualify the mode setter through Which Off's Hibernate branch and
           the native sm_power state machine, including its state names. */
        for (const uint32_t *q = p + 8; q + 16 < p + 0x400 && q + 16 < end; ++q) {
            if (q[0] != 0xe92d4010u || q[2] != 0xe3a01004u || q[3] != 0xe1a04000u ||
                q[6] != 0xe3540005u || q[7] != 0x979ff104u) continue;
            const uint32_t *get = branch(q + 1), *slot;
            if (!get || get[1] != 0xe92d4010u || get[2] != 0xe5d23000u ||
                get[3] != 0xe24dd010u || get[4] != 0xe3530006u ||
                get[5] != 0x979ff103u || !(slot = literal(get, 2)) || *slot != p[3] ||
                !ram_range(get[13], 8)) continue;
            const uint32_t *hibernate = (const uint32_t *)(uintptr_t)get[13];
            if (hibernate[0] != 0xe3a03005u || hibernate[1] != 0xe1a04003u ||
                !ram_range(q[14], 12)) continue;
            const uint32_t *action = (const uint32_t *)(uintptr_t)q[14];
            if (action[1] != 0xe3a02000u || action[2] != 0xe3a0100du ||
                !(slot = literal(action, 0)) || !ram_range(*slot, 0x9c)) continue;
            const uint32_t *context = (const uint32_t *)(uintptr_t)*slot;
            if (memcmp(context + 1, "sm_power", 9) || context[9] != 21 ||
                context[10] != 18 || !ram_range(context[12], 18 * 4)) continue;
            const uint32_t *names = (const uint32_t *)(uintptr_t)context[12];
            if (!ram_range(names[1], 7) || !ram_range(names[7], 10) ||
                memcmp((const void *)(uintptr_t)names[1], "Active", 7) ||
                memcmp((const void *)(uintptr_t)names[7], "Ship Mode", 10)) continue;
            power->set_mode = (void *)p;
            power->mode = (const volatile unsigned char *)(uintptr_t)p[3];
            power->phase = context + 0x98 / 4;
            return true;
        }
    }
    return false;
}

static void restore_mode(Power *power) {
    if (!power->pending) return;
    if (*power->mode == 6) power->set_mode(power->previous_mode);
    power->pending = power->observed = false;
}

static void update(Power *power) {
    if (!power->pending) return;
    unsigned phase = *power->phase;
    /* Ship Mode has already consumed the override; Active also covers a
       rejected request returning from the native approval handshake. */
    if (phase == 7 || (phase == 1 && power->observed)) restore_mode(power);
    else if (phase != 1) power->observed = true;
}

static bool tick(void *context) {
    update(context);
    return false;
}

static void event(void *context, struct s_ns_event *native_event) {
    (void)native_event;
    update(context);
}

static void menu_action(void *button, unsigned command, unsigned event) {
    (void)button; (void)command;
    if (!state->enabled || state->pending || (event != 0x14c0bu && event != 0x14c0du)) return;
    state->previous_mode = *state->mode;
    state->pending = true;
    state->observed = false;
    state->set_mode(6);
    struct s_ns_event packet = {.modifiers = 4};
    state->send(&packet, 0xf000, FALSE, TRUE);
}

static bool fail(const char *message, const char **error) {
    snprintf(last_error, sizeof(last_error), "%s", message);
    if (state) snprintf(state->issue, sizeof(state->issue), "%.159s", message);
    *error = last_error;
    return false;
}

static bool apply(bool enabled, const char **error) {
    if (!state) {
        if (!enabled) return true;
        storage = (Power){.action = menu_action};
        if (!bind_native(&storage)) return fail("Native power off unavailable", error);
        bool fresh;
        state = resident_install(POWER_ID, NKITS_BUILD_ID, &storage, sizeof(storage),
                                 tick, event, &fresh, error);
        if (!state) return false;
        retained |= fresh;
        if (fresh) state->send = resident_native(e_send_key_event);
    }
    if (!state->send) return fail("Native power off unavailable", error);
    if (!enabled) restore_mode(state);
    if (!settings_menu(&state->menu, SETTINGS_POWER, enabled, state->action, error))
        return fail(*error, error);
    state->enabled = enabled;
    state->issue[0] = '\0';
    return true;
}

bool power_init(const char **error) {
    *error = NULL;
    state = NULL;
    bool enabled = false;
    if (!settings_flag(POWER_KEY, &enabled, false, error)) return false;
    if (!enabled) return true;
    state = resident_find(POWER_ID, NKITS_BUILD_ID, sizeof(storage), error);
    if (*error) return false;
    return apply(state ? state->enabled : enabled, error);
}

bool power_enabled(void) {
    return state && state->enabled;
}

const char *power_issue(void) {
    return state && state->issue[0] ? state->issue : NULL;
}

bool power_set_enabled(bool enabled, const char **error) {
    *error = NULL;
    bool previous = power_enabled();
    if (!apply(enabled, error)) return false;
    if (settings_flag(POWER_KEY, &enabled, true, error)) return true;
    char detail[sizeof(last_error)];
    snprintf(detail, sizeof(detail), "%s", *error);
    const char *rollback;
    if (enabled && !previous && !apply(false, &rollback))
        snprintf(last_error, sizeof(last_error), "Power off menu was not saved; could not restore the previous menu: %.300s", detail);
    else if (!power_enabled())
        snprintf(last_error, sizeof(last_error), "Power off menu removed for this session; settings were not saved: %.300s", detail);
    else snprintf(last_error, sizeof(last_error), "%s", detail);
    if (state) snprintf(state->issue, sizeof(state->issue), "%.159s", last_error);
    *error = last_error;
    return false;
}

bool power_retained(void) {
    return retained;
}
