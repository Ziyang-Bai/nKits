#include "ime_platform.h"

#include "common/resident.h"
#include "common/input_symbols.h"

#include <libndls.h>
#include <stddef.h>
#include <string.h>

#define JUMP 0xe51ff004u

struct ImeNative {
    uint32_t marker;
    uintptr_t functions[3], event, rollback;
    uintptr_t d2_vtable, entry_vtable, ml_entry_vtable;
    uint32_t entry_event, ml_entry_event;
    uintptr_t app, icon_vtable;
    uintptr_t draw, move, measure, select_font, pen, chinese, regular;
    uintptr_t get, finish, add, clear;
    uint32_t finish_call;
};

static const struct ImeNative platforms[] = {
    {0x1042aee0u, {0x10030668u, 0x10031598u, 0x10066d38u},
     0x105152d4u, 0x1058b08cu, 0x10bb7874u, 0x10bd2d5cu, 0x10bd2a40u,
     0x1060b46cu, 0x106078e0u, 0x113d0eccu, 0x10bd1e84u,
     0x103df380, 0x103d2ae0, 0x103dfbe8, 0x103dfd78, 0x11493190, 0x10c632f8, 0x10d3af5c,
     0x105edfa0, 0x105ee20c, 0x105ee21c, 0x105ee2f8, 0xebea8d3a},
    {0x10429ec0u, {0x10030558u, 0x10031488u, 0x100670f8u},
     0x105142b4u, 0x1058a064u, 0x10b4ee1cu, 0x10b6a304u, 0x10b69fe8u,
     0x1060a2ccu, 0x10606740u, 0x113676ccu, 0x10b6942cu,
     0x103de360, 0x103d1ac0, 0x103debc8, 0x103ded58, 0x11429988, 0x10bfa988, 0x10cd25ec,
     0x105ece04, 0x105ed070, 0x105ed080, 0x105ed15c, 0xebea9290}
};

extern void ime_event_entry(void), ime_rollback_entry(void);
extern void ime_glyph_entry(void), ime_copy_entry(void);
extern uint32_t ime_glyph_resume;
extern int ime_glyph_original(const uint16_t *text, int mode, int offset, int count);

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
    p->glyph_entry = (uint32_t)ime_glyph_entry;
    p->copy_entry = (uint32_t)ime_copy_entry;
    p->copy_trampoline[0] = 0xe92d47f0;
    p->copy_trampoline[1] = 0xe1a09000;
    p->copy_trampoline[2] = JUMP;
    p->copy_trampoline[3] = native->add + 8;
    p->add = (void *)p->copy_trampoline;
    ime_glyph_resume = native->draw + 8;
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

bool ime_platform_glyphs(ImePlatform *p, bool enabled) {
    const struct ImeNative *os = p->native;
    volatile uint32_t *draw = (volatile uint32_t *)os->draw;
    const uint32_t *move = (void *)os->move, *measure = (void *)os->measure;
    const uint32_t *select = (void *)os->select_font;
    if (draw[2] != 0x13510003 || draw[3] != 0xe1a04001 ||
        move[0] != 0xe59f2078 || move[0x84 / 4] != os->pen ||
        measure[0] != 0xe92d4ff0 || measure[0xa8 / 4] != os->pen ||
        select[0] != 0xe59fc204 || select[1] != 0xe92d40f0 ||
        *(const uint32_t *)(os->chinese + 12) != 0x687a ||
        *(const uint32_t *)(os->regular + 12) != 0x313172) return false;

    unsigned mask = resident_lock();
    bool installed = draw[0] == JUMP && draw[1] == p->glyph_entry;
    bool ok = installed || (draw[0] == 0xe92d4070 && draw[1] == 0xe3510000);
    if (ok && installed != enabled) {
        draw[1] = enabled ? p->glyph_entry : 0xe3510000;
        draw[0] = enabled ? JUMP : 0xe92d4070;
        clear_cache();
    }
    resident_unlock(mask);
    return ok;
}

static const uint16_t plain[] = {'t','e','x','t','/','p','l','a','i','n',0};

static bool clipboard_matches(const struct ImeNative *os) {
    const volatile uint32_t *get = (void *)os->get, *finish = (void *)os->finish;
    const volatile uint32_t *add = (void *)os->add, *clear = (void *)os->clear;
    return get[0] == 0xe92d4ff0 && get[1] == 0xe59f512c && get[2] == 0xe24dd00c &&
        finish[0] == 0xe92d4008 && finish[1] == os->finish_call && finish[2] == 0xe3a00000 &&
        add[2] == 0xe24dd010 && add[3] == 0xe1a00002 &&
        clear[0] == 0xe92d41f0 && clear[1] == 0xe59f6190 && clear[2] == 0xe59f4190;
}

bool ime_platform_clipboard(ImePlatform *p, bool enabled) {
    if (!clipboard_matches(p->native)) return false;
    volatile uint32_t *add = (void *)p->native->add;
    unsigned mask = resident_lock();
    bool installed = add[0] == JUMP && add[1] == p->copy_entry;
    bool ok = installed || (add[0] == p->copy_trampoline[0] && add[1] == p->copy_trampoline[1]);
    if (ok && installed != enabled) {
        add[1] = enabled ? p->copy_entry : p->copy_trampoline[1];
        add[0] = enabled ? JUMP : p->copy_trampoline[0];
        clear_cache();
    }
    resident_unlock(mask);
    return ok;
}

/* Native copy publishes several formats. Only text/plain carries counted
   UTF-8, without a terminator. Never read a control's text or selection. */
int ime_platform_copy(const char *text, size_t length, const uint16_t *mime) {
    ImePlatform *p = native_state;
    int result = p->add(text, length, mime);
    if (!result) {
        for (unsigned i = 0; i < sizeof(plain) / sizeof(*plain); ++i)
            if (mime[i] != plain[i]) return result;
        p->copied(p->context, text, length);
    }
    return result;
}

bool ime_platform_send(ImePlatform *p, const char *text, size_t length) {
    const struct ImeNative *os = p->native;
    const volatile uint32_t *add = (void *)os->add;
    if (!clipboard_matches(os) || add[0] != JUMP || add[1] != p->copy_entry) return false;
    int (*clear)(void) = (void *)os->clear;
    int (*finish)(void) = (void *)os->finish;
    if (clear() || p->add(text, length, plain)) return false;
    return finish() == 0;
}

void ime_platform_clear(ImePlatform *p, const char *text, size_t length) {
    const struct ImeNative *os = p->native;
    if (!clipboard_matches(os)) return;
    int (*get)(const char **, const uint16_t *) = (void *)os->get;
    int (*clear)(void) = (void *)os->clear;
    const char *current;
    if (get(&current, plain) == (int)length && !memcmp(current, text, length)) clear();
}

/* The native layout already reserves a full cell. Substitute only the ink,
   restoring both font and pen so selection and the next run stay aligned. */
int ime_platform_glyph(const uint16_t *text, int mode, int offset, int count) {
    const struct ImeNative *os = native_state->native;
    const uint32_t *pen = (void *)os->pen;
    uint16_t latin[] = {full_width_latin(*text), 0};
    if (!latin[0] || pen[0x8c / 4] != os->chinese)
        return ime_glyph_original(text, mode, offset, count);

    int x = pen[0x64 / 4], y = pen[0x68 / 4];
    int width = *(const uint16_t *)(os->chinese + 0x62);
    int (*measure)(int) = (void *)os->measure;
    void (*move)(int, int) = (void *)os->move;
    void (*font)(uintptr_t) = (void *)os->select_font;
    font(os->regular);
    move(x + (width - measure(latin[0])) / 2, y);
    int result = ime_glyph_original(latin, mode, offset, count);
    font(os->chinese);
    move(x + width, y);
    return result;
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
    if (!options || options[0] || options[1] || p->epoch != epoch) return false;
    *target = (ImeTarget){root, focus, editor, epoch};
    return true;
}

static const uint32_t *application(const ImePlatform *p) {
    return (const uint32_t *)(uintptr_t)*(const uint32_t *)p->native->app;
}

bool ime_platform_chinese(const ImePlatform *p) {
    const uint32_t *app = application(p);
    return app && app[0x700 / 4] == 1;
}

/* Status slot 2 shares the language icon with Shift, Ctrl and Caps Lock.
   Its parent moves between the document and home layouts. */
bool ime_platform_status(const ImePlatform *p, unsigned *x, unsigned *y) {
    const uint32_t *app = application(p);
    if (!app) return false;
    const uint32_t *icon = (const uint32_t *)(uintptr_t)app[0x6cc / 4];
    if (!icon || icon[0] != p->native->icon_vtable || icon[3] != 18 || icon[4] != 18 ||
        icon[0xf4 / 4] != 0x73797374u) return false;
    unsigned id = icon[0xf0 / 4];
    if (id != 0x13c && id != 0x19a && id != 0x19b) return false;
    unsigned left = 0, top = 0;
    for (; icon; icon = (const uint32_t *)(uintptr_t)icon[0x28 / 4]) {
        left += icon[1];
        top += icon[2];
    }
    if (left > 320 - 18 || top > 240 - 18) return false;
    *x = left;
    *y = top;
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
