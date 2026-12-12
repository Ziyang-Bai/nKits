#include "save.h"
#include "settings.h"
#include "common/resident.h"
#include "resident_build.h"

#include <libndls.h>
#include <stdio.h>
#include <string.h>

#define SAVE_ID 0x6e435356u
#define SAVE_KEY "skip_save_confirmation"
#define JUMP 0xe51ff004u

typedef struct {
    volatile uint32_t *entry;
    volatile uint32_t *startup;
    uint32_t original[2];
    uint32_t target;
    bool enabled, pending;
    const char *issue;
} Save;

static Save storage, *state;
static bool retained;
static char last_error[FILENAME_MAX + 160];

extern int resident_publish(volatile uint32_t *, uint32_t *, uint32_t, uint32_t);

static unsigned skip(unsigned *flag) {
    if (flag) *flag = 0;
    return 0x13f2;
}

static bool ram_range(uintptr_t address, size_t size) {
    return !(address & 3) && address >= 0x10000000u && address < 0x14000000u &&
        size <= 0x14000000u - address;
}

static volatile uint32_t *save_entry(void) {
    /* Ndless 37d61aa: resources/utils.c OS IDs 47-49; persistency.c save table. */
    switch (*(const uint32_t *)0x10000020u) {
        case 0x10429ec0u: return (volatile uint32_t *)0x10027bdcu;
        case 0x1042a600u: return (volatile uint32_t *)0x10027cbcu;
        case 0x1042aee0u: return (volatile uint32_t *)0x10027cecu;
        default: return NULL;
    }
}

/* CX II non-CAS/CAS 6.4.0.74 RAM, including all nullable outputs. */
static const uint32_t native_words[] = {
    0xe92d4ff0u, 0xe59f529cu, 0xe2504000u, 0xe5953000u,
    0xe24ddf45u, 0xe58d310cu, 0x13a03000u, 0x15843000u,
    0xe3510000u, 0x13a03000u, 0x15813000u, 0xe3520000u,
    0x13a03000u, 0x15823000u, 0xe1a07001u, 0xe1a06002u
};

static bool native_entry(const volatile uint32_t *entry, unsigned first) {
    for (unsigned i = first; i < sizeof(native_words) / sizeof(*native_words); ++i)
        if (entry[i] != native_words[i]) return false;
    return true;
}

static const uint32_t *literal(const uint32_t *instruction, unsigned reg) {
    if ((*instruction & 0xfffff000u) != (0xe59f0000u | reg << 12)) return NULL;
    uintptr_t address = (uintptr_t)instruction + 8 + (*instruction & 0xfffu);
    return ram_range(address, 4) ? (const uint32_t *)address : NULL;
}

static volatile uint32_t *startup_hook(const volatile uint32_t *entry, const uint32_t **saved) {
    /* r2023 and 37d61aa share this wrapper/body. The installer stores the
       original instructions in HOOK_INSTALL's four-word return trampoline. */
    static const uint32_t wrapper[] = {
        0xe92d5fffu, 0xe50d0004u, 0xe24f0014u, 0xe580d000u, 0xe51d0004u
    };
    static const uint32_t body[] = {
        0xe59f3038u, 0xe5933000u, 0xe5932000u, 0xe3520000u,
        0x13a01000u, 0x15821000u, 0xe59f2024u, 0xe5832000u,
        0xe52de004u, 0xe28fe020u, 0xe59ee000u, 0xe52de004u,
        0xe89d6000u, 0xe8bd5fffu, 0xe12fff1eu, 0xe12fff1eu
    };
    if (entry[0] != JUMP || !ram_range(entry[1], 1024)) return NULL;
    const uint32_t *hook = (const uint32_t *)(uintptr_t)entry[1];
    if (hook[0] != 0xea000000u || memcmp(hook + 2, wrapper, sizeof(wrapper)) ||
        (hook[7] & 0xff000000u) != 0xea000000u) return NULL;
    uintptr_t address = (uintptr_t)(hook + 7) + 8 + ((int32_t)(hook[7] << 8) >> 6);
    if (!ram_range(address, sizeof(body) + 8)) return NULL;
    const uint32_t *code = (const uint32_t *)address;
    if (memcmp(code, body, sizeof(body)) ||
        code[16] != (uint32_t)(uintptr_t)(hook + 1) || code[17] != 0x13f2u) return NULL;

    const uint32_t *found = NULL;
    /* Match the ARM HOOK_INSTALL stores and its literal hook target, not an
       arbitrary copy of the native prologue elsewhere in RAM. */
    for (const uint32_t *p = hook + 8; p + 15 < hook + 256; ++p) {
        const uint32_t *base = literal(p, 2), *jump = literal(p + 5, 1);
        const uint32_t *target = literal(p + 9, 0);
        unsigned offset = p[4] & 0xfffu;
        if (!base || !jump || !target || *jump != JUMP || *target != entry[1] ||
            offset > 0xff3u || p[1] != 0xe2831008u ||
            p[2] != (0xe5821000u | (offset + 12)) || p[3] != 0xe5931000u ||
            p[4] != (0xe5821000u | offset) || p[6] != 0xe5930004u ||
            p[7] != 0xe5831000u || p[8] != (0xe5820000u | (offset + 4)) ||
            p[10] != 0xe5830004u || p[11] != (0xe5821000u | (offset + 8)) ||
            (p[12] & 0xff000000u) != 0xeb000000u) continue;
        uintptr_t backup = (uintptr_t)*base + offset;
        if (!ram_range(backup, 16)) return NULL;
        const uint32_t *words = (const uint32_t *)backup;
        if (words[0] != native_words[0] || words[1] != native_words[1] ||
            words[2] != JUMP || words[3] != (uint32_t)(uintptr_t)(entry + 2) || found)
            return NULL;
        found = words;
    }
    if (!found) return NULL;
    *saved = found;
    return (volatile uint32_t *)(uintptr_t)hook;
}

static bool owned(const Save *save) {
    return save->entry[0] == JUMP && save->entry[1] == save->target;
}

static bool install(Save *save) {
    return resident_publish(save->entry, (uint32_t *)(uintptr_t)save->target,
                            save->entry[0], save->entry[1]);
}

static void restore(Save *save) {
    save->entry[1] = save->original[1];
    save->entry[0] = save->original[0];
    clear_cache();
}

static const char *refresh(Save *save, bool enabled, bool defer) {
    if (owned(save)) {
        if (!enabled) restore(save);
    } else if (defer && save->pending && save->startup &&
               save->entry[0] == JUMP && save->entry[1] == (uint32_t)(uintptr_t)save->startup &&
               !save->startup[1]) {
        return NULL;
    } else if (native_entry(save->entry, 0)) {
        if (enabled && !install(save))
            return "Save confirmation hook changed during installation";
    } else {
        const uint32_t *saved;
        volatile uint32_t *hook;
        if (!native_entry(save->entry, 2) || !(hook = startup_hook(save->entry, &saved)) ||
            saved[0] != save->original[0] || saved[1] != save->original[1])
            return "Save confirmation hook conflict; restart calculator";
        /* A silent installer close need not call this hook at all. Only
           startup timer work waits; foreground and returned native events
           are already past the installer close. */
        if (defer && !hook[1]) {
            save->startup = hook;
            save->pending = true;
            return NULL;
        }
        if (enabled) {
            if (!install(save)) return "Save confirmation hook changed during installation";
        } else restore(save);
    }
    save->pending = false;
    return NULL;
}

static void update(void *context, bool defer) {
    Save *save = context;
    if (!save->enabled && !save->pending) return;
    unsigned mask = resident_lock();
    save->issue = refresh(save, save->enabled, defer);
    if (save->issue) save->pending = false;
    resident_unlock(mask);
}

static bool tick(void *context) {
    update(context, true);
    return false;
}

static void event(void *context, struct s_ns_event *native_event) {
    (void)native_event;
    /* Repair a late Ndless uninstall before the OS consumes Ctrl+W. */
    update(context, false);
}

static bool fail(const char *message, const char **error) {
    if (message != last_error) snprintf(last_error, sizeof(last_error), "%s", message);
    *error = last_error;
    return false;
}

static bool apply(bool enabled, bool defer, const char **error) {
    volatile uint32_t *entry = save_entry();
    if (!entry) return enabled ? fail("Save confirmation switch requires CX II OS 6.4.0.74", error) : true;
    if (!state) {
        const uint32_t *saved = NULL;
        volatile uint32_t *hook = NULL;
        if (native_entry(entry, 0)) {
            if (!enabled) return true;
        } else if (!native_entry(entry, 2) || !(hook = startup_hook(entry, &saved))) {
            return enabled ? fail("Save confirmation hook conflict; restart calculator", error) : true;
        }
        storage = (Save){
            .entry = entry, .startup = hook, .target = (uint32_t)(uintptr_t)skip,
            .original = {saved ? saved[0] : entry[0], saved ? saved[1] : entry[1]}
        };
        if (!enabled && (!defer || hook[1])) {
            unsigned mask = resident_lock();
            const char *issue = refresh(&storage, false, defer);
            resident_unlock(mask);
            if (issue) return fail(issue, error);
            if (!storage.pending) return true;
        }
        bool fresh;
        state = resident_install(SAVE_ID, NKITS_BUILD_ID, &storage, sizeof(storage),
                                 tick, event, &fresh, error);
        if (!state) return false;
        retained |= fresh;
    }
    unsigned mask = resident_lock();
    const char *issue = refresh(state, enabled, defer);
    bool ok = !issue;
    if (ok) { state->enabled = enabled; state->issue = NULL; }
    else state->pending = false;
    resident_unlock(mask);
    return ok ? true : fail(issue, error);
}

bool save_init(const char **error) {
    *error = NULL;
    state = NULL;
    if (save_entry()) {
        state = resident_find(SAVE_ID, NKITS_BUILD_ID, sizeof(storage), error);
        if (*error) return false;
        if (state) return apply(state->enabled, nl_isstartup(), error);
    }
    bool enabled = false;
    return settings_flag(SAVE_KEY, &enabled, false, error) && apply(enabled, nl_isstartup(), error);
}

bool save_enabled(void) {
    return state && state->enabled;
}

const char *save_issue(void) {
    return state ? state->issue : NULL;
}

bool save_set_enabled(bool enabled, const char **error) {
    *error = NULL;
    bool previous = save_enabled();
    if (!apply(enabled, false, error)) return false;
    if (settings_flag(SAVE_KEY, &enabled, true, error)) return true;
    char detail[sizeof(last_error)];
    snprintf(detail, sizeof(detail), "%s", *error);
    const char *rollback;
    if (enabled && !previous && !apply(false, false, &rollback))
        snprintf(last_error, sizeof(last_error), "Save switch was not saved; could not restore confirmation: %.300s", detail);
    else if (!save_enabled())
        snprintf(last_error, sizeof(last_error), "Confirmation restored for this session; settings were not saved: %.300s", detail);
    else snprintf(last_error, sizeof(last_error), "%s", detail);
    *error = last_error;
    return false;
}

bool save_retained(void) {
    return retained;
}
