#include "ime_platform.h"

#include "common/resident.h"

#include <libndls.h>
#include <stddef.h>

#define JUMP 0xe51ff004u

struct ImeNative {
    uint32_t marker;
    uintptr_t functions[3], event, rollback;
    uintptr_t d2_vtable, entry_vtable, ml_entry_vtable;
    uint32_t entry_event, ml_entry_event;
};

static const struct ImeNative platforms[] = {
    {0x1042aee0u, {0x10030668u, 0x10031598u, 0x10066d38u},
     0x105152d4u, 0x1058b08cu, 0x10bb7874u, 0x10bd2d5cu, 0x10bd2a40u,
     0x1060b46cu, 0x106078e0u},
    {0x10429ec0u, {0x10030558u, 0x10031488u, 0x100670f8u},
     0x105142b4u, 0x1058a064u, 0x10b4ee1cu, 0x10b6a304u, 0x10b69fe8u,
     0x1060a2ccu, 0x10606740u}
};

extern int resident_publish(volatile uint32_t *, uint32_t *, uint32_t, uint32_t);
extern void ime_event_entry(void), ime_rollback_entry(void);

static ImePlatform *native_state;

static bool native_matches(const struct ImeNative *native) {
    static const uint32_t fingerprints[][4] = {
        {0xe92d4010u, 0xebffffb2u, 0xe3500000u, 0x18bd8010u},
        {0xe92d4010u, 0xebfffc31u, 0xe3500000u, 0x08bd8010u},
        {0xe3510000u, 0x13500000u, 0xe92d4070u, 0xe1a05001u}
    };
    for (unsigned i = 0; i < sizeof(fingerprints) / sizeof(fingerprints[0]); ++i) {
        const volatile uint32_t *p = (const volatile uint32_t *)native->functions[i];
        for (unsigned j = 0; j < 4; ++j)
            if (p[j] != fingerprints[i][j]) return false;
    }
    const volatile uint32_t *event = (const volatile uint32_t *)native->event;
    const volatile uint32_t *rollback = (const volatile uint32_t *)native->rollback;
    return event[2] == 0xe1a05001u && event[3] == 0xebfff682u &&
        rollback[2] == 0xe1a04000u && rollback[3] == 0xe3530001u &&
        *(const volatile uint32_t *)(native->d2_vtable + 4) == native->event &&
        *(const volatile uint32_t *)(native->entry_vtable + 4) == native->entry_event &&
        *(const volatile uint32_t *)(native->ml_entry_vtable + 4) == native->ml_entry_event;
}

static bool installed(const ImePlatform *p) {
    const volatile uint32_t *event = (const volatile uint32_t *)p->native->event;
    const volatile uint32_t *rollback = (const volatile uint32_t *)p->native->rollback;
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
    const struct ImeNative *native = NULL;
    if (hwtype() == 1 && nl_hwsubtype() != 1 && is_cx2 && nl_ndless_rev() >= 2023) {
        uint32_t marker = *(const volatile uint32_t *)0x10000020u;
        for (unsigned i = 0; i < sizeof(platforms) / sizeof(platforms[0]); ++i)
            if (platforms[i].marker == marker) native = &platforms[i];
    }
    if (!native) {
        p->ready = false;
        *error = "CX II OS 6.4.0.74 / Ndless r2023 required";
        return false;
    }
    /* A second control invocation must not leave addresses from its unloaded image. */
    if (!reopened) p->native = native;
    if (!lost || !native_matches(native)) {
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
    volatile uint32_t *event = (volatile uint32_t *)native->event;
    volatile uint32_t *rollback = (volatile uint32_t *)native->rollback;
    unsigned mask = resident_lock();
    if (event[0] != 0xe92d40f8u || event[1] != 0xe1a04000u ||
        rollback[0] != 0xe92d4010u || rollback[1] != 0xe5903110u) {
        resident_unlock(mask);
        *error = "Text input hook conflict; restart calculator";
        return false;
    }
    p->context = context;
    p->lost = lost;
    p->get_root = (void *)native->functions[0];
    p->get_focus = (void *)native->functions[1];
    p->dispatch = (void *)native->functions[2];
    p->event_trampoline[0] = event[0];
    p->event_trampoline[1] = event[1];
    p->event_trampoline[2] = JUMP;
    p->event_trampoline[3] = native->event + 8;
    p->rollback_trampoline[0] = rollback[0];
    p->rollback_trampoline[1] = rollback[1];
    p->rollback_trampoline[2] = JUMP;
    p->rollback_trampoline[3] = native->rollback + 8;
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
    if (vtable == p->native->d2_vtable) editor = focus;
    else if (vtable == p->native->entry_vtable || vtable == p->native->ml_entry_vtable) {
        editor = *(void **)((char *)focus + 0xd8);
        if (!editor || *(const uint32_t *)editor != p->native->d2_vtable) return false;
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
