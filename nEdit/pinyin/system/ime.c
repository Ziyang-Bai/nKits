#include "../system.h"
#include "ime_platform.h"
#include "ime_ui.h"
#include "resident_build.h"
#include "common/resident.h"
#include "nEdit/pinyin/engine.h"
#include "nEdit/src/utf8.h"

#include <libndls.h>
#include <stdio.h>
#include <string.h>

#define IME_ID 0x6e494d45u
#define PREVIEW_COLUMNS 16u

static struct Ime {
    bool enabled, chinese, ready, foreground;
    bool hint;
    uint32_t hint_started;
    PinyinOptions options;
    PinyinPhrases *phrases;
    char clipboard[PINYIN_CLIPBOARD_BYTES + 1];
    uint16_t paste[PINYIN_CLIPBOARD_BYTES + 1];
    size_t bytes, page, pages;
    UiLanguage language;
    bool preview;
    PinyinState pinyin;
    ImeView view;
    ImeTarget target;
    ImePlatform platform;
    ImeUi ui;
    unsigned char owned[256];
    bool repeatable[256];
} storage, *ime = &storage;
static bool retained;

static bool same_target(const ImeTarget *a, const ImeTarget *b) {
    return a->root == b->root && a->focus == b->focus && a->editor == b->editor &&
        a->epoch == b->epoch;
}

static void cancel(void *context) {
    struct Ime *state = context;
    state->hint = false;
    state->preview = false;
    pinyin_reset(&state->pinyin);
    state->target.root = state->target.focus = state->target.editor = NULL;
    state->target.epoch = 0;
    ime_platform_watch(&state->platform, NULL);
    ime_ui_restore(&state->ui);
    ime_ui_hide(&state->ui);
}

static bool commit(void *context, const char *text, size_t length) {
    struct Ime *state = context;
    uint16_t value[PINYIN_PHRASE_BYTES + 1];
    (void)length;
    ui_utf8_to_u16(text, value, sizeof(value) / sizeof(*value));
    ImeSubmitResult result = ime_platform_submit(&state->platform, &state->target, value);
    if (result == IME_SUBMIT_LOST) cancel(state);
    return result == IME_SUBMIT_OK;
}

/* Shift/Ctrl change logical codes. Shared code families keep their releases paired. */
static unsigned owner(unsigned key) {
    static const unsigned char letters[] = {
        0x66, 0x46, 0x26, 0x85, 0x65, 0x45, 0x25, 0x84, 0x64,
        0x44, 0x24, 0x83, 0x63, 0x43, 0x23, 0x82, 0x62, 0x42,
        0x22, 0x81, 0x62, 0x42, 0x22, 0x80, 0x60, 0x40
    };
    if (key >= 0xb0 && key <= 0xc9) key = letters[key - 0xb0];
    switch (key) {
        case 0xf1: case 0xda: return 0x07;
        case 0xf2: case 0xdb: return 0x27;
        case 0xf3: case 0xdc: return 0x17;
        case 0xf4: case 0xdd: return 0x37;
        case 0xef: return 0x96;
        case 0xe3: return 0x15;
        case 0xed: return 0x95;
        case 0xf8: return 0xa7;
        case 0xa6: return 0x10;
        case 0xd9: return 0x31;
        case 0xd3: return 0x33;
        case 0x61: return 0x62;
        case 0x41: return 0x42;
        case 0x21: return 0x22;
        default: return key;
    }
}

static void consume(struct Ime *state, struct s_ns_event *event, unsigned key, bool repeatable) {
    if (!(event->modifiers & 0x20)) ++state->owned[key];
    state->repeatable[key] = repeatable;
    event->type = 0;
}

static void clear_clipboard(struct Ime *state) {
    memset(state->clipboard, 0, sizeof(state->clipboard));
    memset(state->paste, 0, sizeof(state->paste));
    state->bytes = state->pages = state->page = 0;
}

static bool send_selection(struct Ime *state, const PinyinSystemRequest *request) {
    if (!request->clipboard || !request->length || request->length > PINYIN_CLIPBOARD_BYTES)
        return false;
    size_t chars = 0;
    for (size_t i = 0; i < request->length; ++chars) {
        uint32_t value;
        int n = decode_utf8((const uint8_t *)request->clipboard + i, request->length - i, &value);
        if (n <= 0 || !value) return false;
        i += n;
    }
    cancel(state);
    clear_clipboard(state);
    memcpy(state->clipboard, request->clipboard, request->length);
    state->bytes = request->length;
    state->pages = (chars + PREVIEW_COLUMNS - 1) / PREVIEW_COLUMNS;
    state->language = request->language;
    ui_utf8_to_u16(state->clipboard, state->paste, PINYIN_CLIPBOARD_BYTES + 1);
    return true;
}

static void preview(struct Ime *state) {
    char line[PREVIEW_COLUMNS * 4 + 1];
    size_t used = 0, skip = state->page * PREVIEW_COLUMNS;
    const char *p = state->clipboard;
    for (size_t i = 0; *p && i < skip + PREVIEW_COLUMNS; ++i) {
        do {
            if (i >= skip) line[used++] = (unsigned char)*p < 32 ? ' ' : *p;
            ++p;
        } while ((*p & 0xc0) == 0x80);
    }
    line[used] = 0;
    ime_ui_clipboard(&state->ui, line, state->language, state->page, state->pages);
    ImeTarget after;
    if (!state->preview || !ime_platform_target(&state->platform, &after) ||
        !same_target(&state->target, &after)) cancel(state);
    else ime_ui_paint(&state->ui);
}

static bool tick(void *context) {
    struct Ime *state = context;
    if (state->foreground) return false;
    if (state->enabled) {
        if (state->hint && (uint32_t)(resident_seconds() - state->hint_started) >= 2) {
            cancel(state);
        }
        ime_ui_paint(&state->ui);
    }
    return false;
}

static void event(void *context, struct s_ns_event *packet) {
    struct Ime *state = context;
    if (!state->enabled || state->foreground) return;
    if (packet->type != 8 && packet->type != 16) {
        if (state->pinyin.length || state->hint || state->preview) {
            ImeTarget target;
            if (packet->click == 8 || !ime_platform_target(&state->platform, &target) ||
                !same_target(&state->target, &target)) {
                ime_ui_restore(&state->ui);
                cancel(state);
            }
        } else if (packet->click == 8) {
            cancel(state);
        }
        return;
    }
    unsigned key = packet->key & 0xffffu;
    bool repeated = (packet->modifiers & 0x20) != 0;
    if (packet->type == 8 && !repeated && state->hint) cancel(state);
    if (key > 255) return;
    unsigned held = owner(key);
    if (packet->type == 16) {
        if (state->owned[held]) {
            if (!repeated) {
                if (!--state->owned[held]) state->repeatable[held] = false;
            }
            packet->type = 0;
        }
        return;
    }
    if (key == 0xaa || key == 0xab) return;
    if (repeated && state->owned[held] && (!state->repeatable[held] ||
            !state->chinese || !state->pinyin.length)) {
        packet->type = 0;
        return;
    }
    if (repeated && !state->owned[held]) return;

    ImeTarget target;
    if (!ime_platform_target(&state->platform, &target)) {
        if (state->pinyin.length) ime_ui_restore(&state->ui);
        cancel(state);
        if (repeated && state->owned[held]) packet->type = 0;
        return;
    }
    if (state->pinyin.length || state->preview) {
        ime_ui_restore(&state->ui);
        if (!same_target(&state->target, &target)) cancel(state);
    }
    unsigned modifiers = packet->modifiers & ~0x30u;
    /* CX II turns Ctrl+Shift into Caps Lock before delivering the V event. */
    bool shortcut = held == owner(0xc5) &&
        (packet->ascii == 22 || packet->ascii == 'V' || packet->ascii == 'v') &&
        ((modifiers >= 5 && modifiers <= 7) ||
         (resident_key_down(&KEY_NSPIRE_CTRL) && resident_key_down(&KEY_NSPIRE_SHIFT)));
    bool flag = key == 0xa7 && !packet->ascii && !modifiers;
    if (state->bytes && (shortcut || (flag && !strcmp(state->pinyin.preedit, "vv")))) {
        cancel(state);
        consume(state, packet, held, false);
        state->target = target;
        ime_platform_watch(&state->platform, &target);
        state->preview = true;
        state->page = 0;
        preview(state);
        return;
    }
    if (state->preview) {
        if (!modifiers && (key == 0x07 || key == 0x27)) {
            if (key == 0x07 && state->page) --state->page;
            if (key == 0x27 && state->page + 1 < state->pages) ++state->page;
            consume(state, packet, held, false);
            preview(state);
            return;
        }
        if (!modifiers && ((key == 0x10 && packet->ascii == 13) || (!key && packet->ascii == 10))) {
            consume(state, packet, held, false);
            ImeSubmitResult result = ime_platform_submit(&state->platform, &state->target, state->paste);
            if (result == IME_SUBMIT_FAILED && state->preview) preview(state);
            else cancel(state);
            return;
        }
        cancel(state);
        if (!modifiers && ((key == 0x15 && packet->ascii == 8) || (key == 0x96 && packet->ascii == 27))) {
            if (key == 0x15) clear_clipboard(state);
            consume(state, packet, held, false);
            return;
        }
    }
    bool letter = (packet->ascii >= 'a' && packet->ascii <= 'z') ||
                  (packet->ascii >= 'A' && packet->ascii <= 'Z');
    if ((modifiers & ~3u) || ((modifiers & 3) && !letter &&
            !(key == 0x15 && packet->ascii == 8))) {
        cancel(state);
        if (repeated && state->owned[held]) packet->type = 0;
        return;
    }
    if (flag) {
        cancel(state);
        state->chinese = !state->chinese;
        consume(state, packet, held, false);
        state->target = target;
        ime_platform_watch(&state->platform, &target);
        state->hint = true;
        state->hint_started = resident_seconds();
        ime_ui_hint(&state->ui, state->chinese);
        ImeTarget after;
        if (!state->hint || !ime_platform_target(&state->platform, &after) ||
                !same_target(&state->target, &after))
            cancel(state);
        else
            ime_ui_paint(&state->ui);
        return;
    }
    if (!state->chinese) return;

    PinyinEvent input = {PINYIN_ACTION_COMMAND, 0};
    bool repeatable = false;
    if ((key == 0x10 && packet->ascii == 13) || (!key && packet->ascii == 10))
        input.action = PINYIN_ACTION_NEWLINE;
    else if (key == 0x96 && packet->ascii == 27) input.action = PINYIN_ACTION_EXIT;
    else if (key == 0x15 && packet->ascii == 8) {
        input.action = PINYIN_ACTION_BACKSPACE;
        repeatable = true;
    } else if (key == 0x07 || key == 0x27 || key == 0x17 || key == 0x37) {
        input.action = key == 0x07 ? PINYIN_ACTION_LEFT :
            key == 0x27 ? PINYIN_ACTION_RIGHT : key == 0x17 ? PINYIN_ACTION_UP : PINYIN_ACTION_DOWN;
        repeatable = true;
    } else if (packet->ascii >= 32 && packet->ascii < 127) {
        input.action = PINYIN_ACTION_TEXT;
        input.character = packet->ascii;
    }
    if (!state->pinyin.length) {
        if (!letter) {
            if (repeated && state->owned[held]) packet->type = 0;
            return;
        }
        state->target = target;
        ime_platform_watch(&state->platform, &target);
    }
    size_t length = state->pinyin.length, page = state->pinyin.page;
    unsigned selected = state->pinyin.selected;
    PinyinResult result = pinyin_step(&state->pinyin, &state->view, input, commit, state);
    if (result != PINYIN_FORWARD) consume(state, packet, held, repeatable);
    if (state->pinyin.length) {
        if (length != state->pinyin.length || page != state->pinyin.page ||
                selected != state->pinyin.selected) {
            pinyin_view(&state->pinyin, &state->options, &state->view);
            ime_ui_draw(&state->ui, &state->view);
        } else {
            ime_ui_show(&state->ui);
        }
        ImeTarget after;
        if (!state->pinyin.length || !ime_platform_target(&state->platform, &after) ||
            !same_target(&state->target, &after))
            cancel(state);
        else
            ime_ui_paint(&state->ui);
    } else {
        cancel(state);
    }
}

static bool prepare(const char **error) {
    bool fresh;
    struct Ime *state = resident_install(IME_ID, NKITS_BUILD_ID, &storage, sizeof(storage),
                                         tick, event, &fresh, error);
    if (!state) return false;
    retained |= fresh;
    ime = state;
    ime->foreground = true;
    /* Later nl_exec calls run in a different image from the resident engine. */
    if (fresh) ime->phrases = &pinyin_phrases;
    if (ime->ready) return true;
    if (!ime_platform_open(&ime->platform, ime, cancel, error)) return false;
    if (!ime_ui_open(&ime->ui)) {
        *error = "Native input candidate display unavailable";
        return false;
    }
    ime->ready = true;
    return true;
}

int pinyin_system_request(PinyinSystemRequest *request) {
    if (!request || request->abi != PINYIN_SYSTEM_ABI || request->size != sizeof(*request))
        return -1;
    request->installed = request->enabled = false;
    request->error[0] = '\0';
    const char *error = NULL;
    if ((unsigned)request->action > PINYIN_SYSTEM_READ) {
        error = "Invalid system input action";
    } else {
        struct Ime *running = resident_find(IME_ID, NKITS_BUILD_ID, sizeof(storage), &error);
        if (!error) {
            ime = running ? running : &storage;
            if (request->action == PINYIN_SYSTEM_ENABLE) {
                if (prepare(&error)) {
                    cancel(ime);
                    ime->chinese = true;
                    ime->options = request->options;
                    pinyin_phrases_load(ime->phrases, get_documents_dir());
                    ime->enabled = true;
                }
            } else if (request->action == PINYIN_SYSTEM_SEND || request->action == PINYIN_SYSTEM_READ) {
                if (!running || !ime->enabled) error = "Enable system Pinyin in nConfig";
                else if (request->action == PINYIN_SYSTEM_SEND) {
                    if (!send_selection(ime, request)) error = "Invalid selection";
                } else if (!ime->bytes || !request->clipboard || request->length <= ime->bytes) {
                    error = "No selection of the requested size";
                } else {
                    memcpy(request->clipboard, ime->clipboard, ime->bytes + 1);
                    request->length = ime->bytes;
                }
            } else if (running && request->action != PINYIN_SYSTEM_QUERY) {
                cancel(ime);
                if (request->action == PINYIN_SYSTEM_DISABLE) {
                    ime->enabled = false;
                    clear_clipboard(ime);
                    ime_ui_close(&ime->ui);
                    ime->ready = false;
                } else if (request->action == PINYIN_SYSTEM_PHRASES) {
                    if (!pinyin_phrases_load(ime->phrases, get_documents_dir()))
                        error = "Could not reload personal phrases";
                } else if (request->action == PINYIN_SYSTEM_CONFIGURE) {
                    ime->options = request->options;
                } else {
                    ime->foreground = request->action == PINYIN_SYSTEM_SUSPEND;
                    if (!ime->foreground) {
                        if (ime->enabled) pinyin_phrases_load(ime->phrases, get_documents_dir());
                        memset(ime->owned, 0, sizeof(ime->owned));
                        memset(ime->repeatable, 0, sizeof(ime->repeatable));
                    }
                }
            }
            request->installed = running != NULL || retained;
            request->enabled = request->installed && ime->enabled;
            if (request->installed) request->options = ime->options;
        }
    }
    if (error) {
        snprintf(request->error, sizeof(request->error), "%s", error);
        return -1;
    }
    return 0;
}

bool pinyin_system_retained(void) {
    return retained;
}
