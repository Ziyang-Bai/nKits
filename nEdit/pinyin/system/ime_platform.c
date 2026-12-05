#include "ime_platform.h"

#include "common/resident.h"

#include <libndls.h>
#include <stddef.h>

#define EVENT_ADDRESS 0x105152d4u
#define ROLLBACK_ADDRESS 0x1058b08cu
#define D2_VTABLE 0x10bb7874u
#define ENTRY_VTABLE 0x10bd2d5cu
#define ML_ENTRY_VTABLE 0x10bd2a40u
#define JUMP 0xe51ff004u

extern int resident_publish(volatile uint32_t *, uint32_t *, uint32_t, uint32_t);
extern void ime_event_entry(void), ime_rollback_entry(void);

static ImePlatform *native_state;

static bool native_matches(void) {
    static const struct {
        uintptr_t address;
        uint32_t words[4];
    } fingerprints[] = {
        {0x10030668u, {0xe92d4010u, 0xebffffb2u, 0xe3500000u, 0x18bd8010u}},
        {0x10031598u, {0xe92d4010u, 0xebfffc31u, 0xe3500000u, 0x08bd8010u}},
        {0x10066d38u, {0xe3510000u, 0x13500000u, 0xe92d4070u, 0xe1a05001u}}
    };
    for (unsigned i = 0; i < sizeof(fingerprints) / sizeof(fingerprints[0]); ++i) {
        const volatile uint32_t *p = (const volatile uint32_t *)fingerprints[i].address;
        for (unsigned j = 0; j < 4; ++j)
            if (p[j] != fingerprints[i].words[j]) return false;
    }
    const volatile uint32_t *event = (const volatile uint32_t *)EVENT_ADDRESS;
    const volatile uint32_t *rollback = (const volatile uint32_t *)ROLLBACK_ADDRESS;
    return event[2] == 0xe1a05001u && event[3] == 0xebfff682u &&
        rollback[2] == 0xe1a04000u && rollback[3] == 0xe3530001u &&
        *(const volatile uint32_t *)(D2_VTABLE + 4) == EVENT_ADDRESS &&
        *(const volatile uint32_t *)(ENTRY_VTABLE + 4) == 0x1060b46cu &&
        *(const volatile uint32_t *)(ML_ENTRY_VTABLE + 4) == 0x106078e0u;
}

static bool installed(const ImePlatform *p) {
    const volatile uint32_t *event = (const volatile uint32_t *)EVENT_ADDRESS;
    const volatile uint32_t *rollback = (const volatile uint32_t *)ROLLBACK_ADDRESS;
    return p->hooks == 3 && event[0] == JUMP && event[1] == p->event_entry &&
        rollback[0] == JUMP && rollback[1] == p->rollback_entry;
}

bool ime_platform_open(ImePlatform *p, void *context,
                       void (*lost)(void *), const char **error) {
    *error = NULL;
    if (!p) {
        *error = "Invalid text input state";
        return false;
    }
    bool reopened = p->opened;
    /* Even a failed first attempt belongs to the retained image. */
    p->opened = true;
    if (hwtype() != 1 || nl_hwsubtype() == 1 || !is_cx2 || nl_ndless_rev() < 2023 ||
        *(const volatile uint32_t *)0x10000020u != 0x1042aee0u) {
        p->ready = false;
        *error = "CX II CAS OS 6.4.0.74 / Ndless r2023 required";
        return false;
    }
    if (!lost || !native_matches()) {
        p->ready = false;
        *error = "Native text input unsupported";
        return false;
    }
    if (reopened) {
        /* A reopened executable is not retained by resident_install. */
        if (!p->ready || !installed(p)) {
            p->ready = false;
            *error = "Text input hook incomplete or changed; restart calculator";
            return false;
        }
        native_state = p;
        return true;
    }
    volatile uint32_t *event = (volatile uint32_t *)EVENT_ADDRESS;
    volatile uint32_t *rollback = (volatile uint32_t *)ROLLBACK_ADDRESS;
    unsigned mask = resident_lock();
    if (event[0] != 0xe92d40f8u || event[1] != 0xe1a04000u ||
        rollback[0] != 0xe92d4010u || rollback[1] != 0xe5903110u) {
        resident_unlock(mask);
        *error = "Text input hook conflict; restart calculator";
        return false;
    }
    p->context = context;
    p->lost = lost;
    p->get_root = (void *)0x10030668u;
    p->get_focus = (void *)0x10031598u;
    p->dispatch = (void *)0x10066d38u;
    p->event_trampoline[0] = event[0];
    p->event_trampoline[1] = event[1];
    p->event_trampoline[2] = JUMP;
    p->event_trampoline[3] = EVENT_ADDRESS + 8;
    p->rollback_trampoline[0] = rollback[0];
    p->rollback_trampoline[1] = rollback[1];
    p->rollback_trampoline[2] = JUMP;
    p->rollback_trampoline[3] = ROLLBACK_ADDRESS + 8;
    p->handle_event = (void *)p->event_trampoline;
    p->rollback = (void *)p->rollback_trampoline;
    p->event_entry = (uint32_t)ime_event_entry;
    p->rollback_entry = (uint32_t)ime_rollback_entry;
    native_state = p;
    if (resident_publish(event, (uint32_t *)ime_event_entry, 0xe92d40f8u, 0xe1a04000u)) {
        p->hooks = 1;
        if (resident_publish(rollback, (uint32_t *)ime_rollback_entry, 0xe92d4010u, 0xe5903110u))
            p->hooks |= 2;
    }
    p->ready = installed(p);
    resident_unlock(mask);
    if (!p->ready) {
        *error = "Text input hook incomplete; restart calculator";
        return false;
    }
    return true;
}

bool ime_platform_target(ImePlatform *p, ImeTarget *target) {
    if (!p || !p->ready || !target) return false;
    unsigned epoch = p->epoch;
    void *root = p->get_root();
    void *focus = p->get_focus();
    if (!root || !focus) return false;
    void *editor;
    uint32_t vtable = *(const uint32_t *)focus;
    if (vtable == D2_VTABLE) editor = focus;
    else if (vtable == ENTRY_VTABLE || vtable == ML_ENTRY_VTABLE) {
        editor = *(void **)((char *)focus + 0xd8);
        if (!editor || *(const uint32_t *)editor != D2_VTABLE) return false;
    } else return false;
    const int *options = *(const int **)((char *)editor + 0x64);
    if (!options || *options != 0 || p->epoch != epoch) return false;
    *target = (ImeTarget){root, focus, editor, epoch};
    return true;
}

void ime_platform_watch(ImePlatform *p, const ImeTarget *target) {
    p->watched = target && target->epoch == p->epoch ? target->editor : NULL;
}

/* These observers run inside native dispatch, never through SDK syscalls. */
int ime_platform_event(void *editor, void *event) {
    ImePlatform *p = native_state;
    unsigned type = *(const unsigned char *)event;
    if (editor == p->watched && (type == 0x51 || type == 0x4f)) {
        p->watched = NULL;
        ++p->epoch;
        p->lost(p->context);
    }
    bool tracking = p->active && editor == p->expected_editor;
    bool expected = false;
    if (tracking) {
        expected = !p->depth && !p->reached && event == p->expected_event && type == 0x0e;
        bool editing = (type >= 0x0b && type <= 0x0f) ||
            type == 0x18 || type == 0x19 || (type >= 0x1b && type <= 0x1d) ||
            type == 0x21 || type == 0x22 || type == 0x25;
        if (expected) p->reached = true;
        else if (editing || type == 0x51 || type == 0x4f) p->ambiguous = true;
        ++p->depth;
    }
    int result = p->handle_event(editor, event);
    if (tracking) {
        --p->depth;
        if (expected && result == 1) p->handled = true;
    }
    return result;
}

void ime_platform_rollback(void *editor) {
    ImePlatform *p = native_state;
    if (p->active && editor == p->expected_editor &&
        *(const unsigned *)((const char *)editor + 0x110) == 1) {
        const unsigned char *undo = *(const unsigned char **)((const char *)editor + 0x10c);
        if (undo && !undo[0] && *(const void *const *)(undo + 0x14))
            p->rejected = true;
    }
    p->rollback(editor);
}

static bool same_target(const ImeTarget *a, const ImeTarget *b) {
    return a->root == b->root && a->focus == b->focus &&
        a->editor == b->editor && a->epoch == b->epoch;
}

ImeSubmitResult ime_platform_submit(ImePlatform *p, const ImeTarget *target,
                                    const uint16_t *text) {
    if (!p || !p->ready || !target || !text) return IME_SUBMIT_FAILED;
    if (!installed(p)) return IME_SUBMIT_LOST;
    if (p->active) {
        p->ambiguous = true;
        return IME_SUBMIT_LOST;
    }
    ImeTarget live;
    if (!ime_platform_target(p, &live) || !same_target(&live, target)) return IME_SUBMIT_LOST;
    /* The outer native transaction owns validation and rollback until it returns. */
    if (*(const unsigned *)((char *)live.editor + 0x110)) return IME_SUBMIT_FAILED;
    uint32_t event[14] = {0};
    event[0] = 0x0e;
    event[3] = (uint32_t)text;
    p->expected_editor = live.editor;
    p->expected_event = event;
    p->depth = 0;
    p->reached = p->handled = p->rejected = p->ambiguous = false;
    p->active = true;
    p->dispatch(live.root, event);
    bool accepted = p->reached && p->handled && !p->rejected;
    bool ambiguous = p->ambiguous;
    p->active = false;
    p->expected_editor = p->expected_event = NULL;
    ImeTarget after;
    if (!installed(p) || !ime_platform_target(p, &after) ||
        !same_target(&live, &after)) return IME_SUBMIT_LOST;
    /* An uncertain edit must not retain a composition that could be inserted twice. */
    if (ambiguous) return IME_SUBMIT_LOST;
    return accepted ? IME_SUBMIT_OK : IME_SUBMIT_FAILED;
}
