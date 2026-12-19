#include "../system.h"
#include "ime_platform.h"
#include "ime_ui.h"
#include "resident_build.h"
#include "common/input_symbols.h"
#include "common/resident.h"
#include "nEdit/pinyin/engine.h"
#include "nEdit/src/utf8.h"

#include <libndls.h>
#include <stdio.h>
#include <string.h>

#define IME_ID 0x6e494d45u
#define PREVIEW_COLUMNS 16u

typedef struct {
    char text[PINYIN_CLIPBOARD_BYTES + 1];
    size_t bytes, pages;
} Clip;

static struct Ime {
    bool enabled, chinese, ready, foreground;
    bool full, symbols, width_hint;
    unsigned symbol;
    PinyinOptions options;
    PinyinPhrases *phrases;
    PinyinLearning *learning;
    Clip clips[PINYIN_CLIPBOARD_ITEMS], *history[PINYIN_CLIPBOARD_ITEMS];
    uint16_t paste[PINYIN_CLIPBOARD_BYTES + 1];
    unsigned count, selected;
    size_t page;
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

static void dismiss(struct Ime *state) {
    state->symbols = state->preview = false;
    pinyin_reset(&state->pinyin);
    ime_ui_clear(&state->ui);
}

static void cancel(void *context) {
    struct Ime *state = context;
    state->target = (ImeTarget){0};
    state->width_hint = false;
    ime_platform_watch(&state->platform, NULL);
    dismiss(state);
    ime_ui_restore(&state->ui);
}

static bool commit(void *context, const char *text, size_t length) {
    struct Ime *state = context;
    uint16_t value[PINYIN_COMMIT_BYTES + 1];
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
        case 0x7b: return 0x79;
        case 0xcd: return 0x20;
        case 0xa6: return 0x10;
        case 0xd0: return 0x50;
        case 0xd1: return 0x73;
        case 0xd2: return 0x53;
        case 0xd3: return 0x33;
        case 0xd4: return 0x72;
        case 0xd5: return 0x52;
        case 0xd6: return 0x32;
        case 0xd7: return 0x71;
        case 0xd8: return 0x51;
        case 0xd9: return 0x31;
        case 0xdf: case 0xf6: return 0x11;
        case 0xe0: case 0xf7: return 0x12;
        case 0xe2: return 0x14;
        case 0xe5: return 0x35;
        case 0xe7: return 0x55;
        case 0xe9: return 0x75;
        case 0xeb: return 0x93;
        case 0xfc: return 0x70;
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

static void clear_current(struct Ime *state) {
    if (!state->options.clipboard || !state->count) return;
    Clip *clip = state->history[0];
    ime_platform_clear(&state->platform, clip->text, clip->bytes);
}

static void clear_clipboard(struct Ime *state) {
    clear_current(state);
    while (state->count) memset(state->history[--state->count], 0, sizeof(Clip));
}

static void delete_clip(struct Ime *state, unsigned index) {
    if (!index) clear_current(state);
    Clip *clip = state->history[index];
    memset(clip, 0, sizeof(*clip));
    --state->count;
    for (unsigned i = index; i < state->count; ++i) state->history[i] = state->history[i + 1];
    state->history[state->count] = clip;
}

static bool copy_text(struct Ime *state, const char *text, size_t length, bool send) {
    if (!text || !length || length > PINYIN_CLIPBOARD_BYTES) return false;
    size_t chars = 0;
    for (size_t i = 0; i < length; ++chars) {
        uint32_t value;
        int n = decode_utf8((const uint8_t *)text + i, length - i, &value);
        if (n <= 0 || !value) return false;
        i += n;
    }
    if (send && state->options.clipboard && !ime_platform_send(&state->platform, text, length))
        return false;
    unsigned index = 0;
    while (index < state->count) {
        Clip *clip = state->history[index];
        if (length == clip->bytes && !memcmp(clip->text, text, length)) break;
        ++index;
    }
    if (index == state->count) {
        if (index == (state->options.clipboard ? PINYIN_CLIPBOARD_ITEMS : 1u)) --index;
        else ++state->count;
        Clip *clip = state->history[index];
        if (clip->bytes > length) memset(clip->text + length, 0, clip->bytes - length);
        memcpy(clip->text, text, length);
        clip->text[length] = 0;
        clip->bytes = length;
        clip->pages = (chars + PREVIEW_COLUMNS - 1) / PREVIEW_COLUMNS;
    }
    Clip *clip = state->history[index];
    while (index) {
        state->history[index] = state->history[index - 1];
        --index;
    }
    state->history[0] = clip;
    return true;
}

static void copied(void *context, const char *text, size_t length) {
    struct Ime *state = context;
    if (state->enabled && state->options.clipboard && !state->foreground)
        copy_text(state, text, length, false);
}

static const char *clipboard_request(struct Ime *state, PinyinSystemRequest *request) {
    if (!state->enabled) return "Enable system Pinyin in nConfig";
    if (!state->options.clipboard && (request->history || request->action == PINYIN_SYSTEM_DELETE ||
                                      request->action == PINYIN_SYSTEM_CLEAR))
        return "Enable clipboard history in nConfig";
    if (request->action == PINYIN_SYSTEM_SEND) {
        if (!copy_text(state, request->clipboard, request->length, true)) return "Could not copy selection";
        cancel(state);
        state->language = request->language;
    } else if (request->action == PINYIN_SYSTEM_CLEAR) {
        cancel(state);
        clear_clipboard(state);
    } else if (request->action == PINYIN_SYSTEM_DELETE) {
        if (request->index >= state->count) return "No such clipboard entry";
        cancel(state);
        delete_clip(state, request->index);
    } else if (!request->history) {
        Clip *clip = state->history[0];
        if (!state->count || !request->clipboard || request->length <= clip->bytes)
            return "No selection of the requested size";
        memcpy(request->clipboard, clip->text, clip->bytes + 1);
        request->length = clip->bytes;
    }
    if (request->history) {
        request->history->count = state->count;
        for (unsigned i = 0; i < state->count; ++i) {
            Clip *clip = state->history[i];
            memcpy(request->history->text[i], clip->text, clip->bytes + 1);
        }
    }
    return NULL;
}

static void preview(struct Ime *state) {
    char line[PREVIEW_COLUMNS * 4 + 1];
    size_t used = 0, skip = state->page * PREVIEW_COLUMNS;
    Clip *clip = state->history[state->selected];
    const char *p = clip->text;
    for (size_t i = 0; *p && i < skip + PREVIEW_COLUMNS; ++i) {
        do {
            if (i >= skip) line[used++] = (unsigned char)*p < 32 ? ' ' : *p;
            ++p;
        } while ((*p & 0xc0) == 0x80);
    }
    line[used] = 0;
    ime_ui_clipboard(&state->ui, line, state->language, state->selected, state->count,
                     state->page, clip->pages);
}

static bool tick(void *context) {
    struct Ime *state = context;
    if (state->enabled && !state->foreground) ime_ui_paint(&state->ui);
    return false;
}

static bool direction(unsigned key) {
    return key == 0x07 || key == 0x27 || key == 0x17 || key == 0x37;
}

static void show_symbols(struct Ime *state) {
    ime_ui_symbols(&state->ui, state->chinese, state->full, state->symbol);
}

static void insert(struct Ime *state, uint32_t cp) {
    uint16_t text[] = {pinyin_width(cp, state->full), 0};
    ImeSubmitResult result = ime_platform_submit(&state->platform, &state->target, text);
    if (result == IME_SUBMIT_LOST) cancel(state);
    else if (result == IME_SUBMIT_OK && state->symbols) dismiss(state);
}

static void symbol_key(struct Ime *state, unsigned key) {
    unsigned count = pinyin_symbol_count(state->chinese);
    unsigned columns = pinyin_symbol_columns(state->chinese);
    unsigned at = state->symbol;
    if (key == 0x07) at = at ? at - 1 : count - 1;
    if (key == 0x27) at = (at + 1) % count;
    if (key == 0x17 && at >= columns) at -= columns;
    if (key == 0x37 && at + columns < count) at += columns;
    if (state->symbol != at) {
        state->symbol = at;
        show_symbols(state);
    }
}

static void key_down(struct Ime *state, struct s_ns_event *packet, unsigned key, unsigned held) {
    unsigned modifiers = packet->modifiers & ~0x30u;
    bool enter = (key == 0x10 && packet->ascii == 13) || (!key && packet->ascii == 10);
    bool escape = key == 0x96 && packet->ascii == 27;
    bool backspace = key == 0x15 && packet->ascii == 8;
    bool flag = key == 0xa7 && !packet->ascii && !modifiers;
    bool punctuation = key == 0x79 && !packet->ascii && !modifiers && state->options.punctuation;
    /* CX II turns Ctrl+Shift into Caps Lock before delivering the V event. */
    bool shortcut = held == owner(0xc5) &&
        (packet->ascii == 22 || packet->ascii == 'V' || packet->ascii == 'v') &&
        ((modifiers >= 5 && modifiers <= 7) ||
         (resident_key_down(&KEY_NSPIRE_CTRL) && resident_key_down(&KEY_NSPIRE_SHIFT)));
    if (state->count && (shortcut || (flag && !strcmp(state->pinyin.preedit, "vv")))) {
        dismiss(state);
        consume(state, packet, held, false);
        state->preview = true;
        state->selected = state->page = 0;
        preview(state);
        return;
    }
    if (key == 0x20 && modifiers && !(modifiers & ~3u)) {
        consume(state, packet, held, false);
        state->full = !state->full;
        state->width_hint = true;
        if (state->symbols) show_symbols(state);
        return;
    }
    if (flag) {
        consume(state, packet, held, false);
        state->chinese = !state->chinese;
        state->width_hint = false;
        if (state->symbols) {
            state->symbol = 0;
            show_symbols(state);
        } else {
            state->preview = false;
            pinyin_language(&state->pinyin);
            ime_ui_clear(&state->ui);
        }
        return;
    }
    if (state->preview) {
        Clip *clip = state->history[state->selected];
        if (!modifiers && direction(key)) {
            if (key == 0x07 && state->page) --state->page;
            if (key == 0x27 && state->page + 1 < clip->pages) ++state->page;
            if (key == 0x17 || key == 0x37) {
                unsigned step = key == 0x17 ? state->count - 1 : 1;
                state->selected = (state->selected + step) % state->count;
                state->page = 0;
            }
            consume(state, packet, held, false);
            preview(state);
            return;
        }
        if (!modifiers && enter) {
            consume(state, packet, held, false);
            ui_utf8_to_u16(clip->text, state->paste, PINYIN_CLIPBOARD_BYTES + 1);
            ImeSubmitResult result = ime_platform_submit(&state->platform, &state->target, state->paste);
            memset(state->paste, 0, sizeof(state->paste));
            if (result == IME_SUBMIT_LOST) cancel(state);
            else if (result == IME_SUBMIT_OK) dismiss(state);
            return;
        }
        if ((!modifiers && backspace) || (modifiers == 4 && held == 0x15)) {
            consume(state, packet, held, false);
            if (modifiers) clear_clipboard(state);
            else delete_clip(state, state->selected);
            if (!state->count) dismiss(state);
            else {
                if (state->selected == state->count) --state->selected;
                state->page = 0;
                preview(state);
            }
            return;
        }
        dismiss(state);
        if (!modifiers && escape) {
            consume(state, packet, held, false);
            return;
        }
    }
    if (state->symbols) {
        if (!modifiers && direction(key)) {
            consume(state, packet, held, true);
            symbol_key(state, key);
            return;
        }
        if (!modifiers && (enter || packet->ascii == ' ')) {
            consume(state, packet, held, false);
            insert(state, pinyin_symbols(state->chinese)[state->symbol]);
            return;
        }
        dismiss(state);
        if (punctuation || (!modifiers && escape)) {
            consume(state, packet, held, false);
            return;
        }
    }
    bool letter = (packet->ascii >= 'a' && packet->ascii <= 'z') ||
                  (packet->ascii >= 'A' && packet->ascii <= 'Z');
    bool printable = packet->ascii >= 32 && packet->ascii < 127 && !direction(key) && key != 0x95;
    if ((modifiers & ~3u) || (modifiers && !letter && !backspace && !(state->full && printable))) {
        dismiss(state);
        return;
    }
    if (!state->chinese && letter && !state->full && state->options.typography &&
        pinyin_english(&state->pinyin, packet->ascii, commit, state)) {
        consume(state, packet, held, false);
        return;
    }
    if (pinyin_active(&state->pinyin) ||
        (state->chinese && (letter || (state->options.typography && printable && !state->full)))) {
        PinyinEvent input = {PINYIN_ACTION_COMMAND, 0};
        if (enter) input.action = PINYIN_ACTION_NEWLINE;
        else if (escape) input.action = PINYIN_ACTION_EXIT;
        else if (backspace) input.action = PINYIN_ACTION_BACKSPACE;
        else if (direction(key)) {
            input.action = key == 0x07 ? PINYIN_ACTION_LEFT :
                key == 0x27 ? PINYIN_ACTION_RIGHT : key == 0x17 ? PINYIN_ACTION_UP : PINYIN_ACTION_DOWN;
        } else if (printable) {
            input.action = PINYIN_ACTION_TEXT;
            input.character = packet->ascii;
        }
        size_t length = state->pinyin.length, page = state->pinyin.page;
        unsigned selected = state->pinyin.selected;
        PinyinResult result = pinyin_step(&state->pinyin, &state->view, input, commit, state);
        if (pinyin_active(&state->pinyin)) {
            if (length != state->pinyin.length || page != state->pinyin.page || state->pinyin.suggestions) {
                pinyin_view(&state->pinyin, &state->options, &state->view);
                ime_ui_draw(&state->ui, &state->view);
            } else if (selected != state->pinyin.selected) {
                state->view.selected = state->pinyin.selected;
                ime_ui_draw(&state->ui, &state->view);
            }
        } else ime_ui_clear(&state->ui);
        if (result != PINYIN_FORWARD) {
            consume(state, packet, held, backspace || direction(key));
            return;
        }
    }
    if (!letter) pinyin_reset(&state->pinyin);
    if (punctuation) {
        consume(state, packet, held, false);
        state->symbols = true;
        state->symbol = 0;
        show_symbols(state);
    } else if (printable && (state->full || (letter && ime_platform_chinese(&state->platform)))) {
        /* A previously enabled stock IME would start its own composition on this letter. */
        consume(state, packet, held, false);
        insert(state, packet->ascii);
    }
}

static void event(void *context, struct s_ns_event *packet) {
    struct Ime *state = context;
    if (!state->enabled || state->foreground) return;
    bool down = packet->type == 8;
    unsigned key = packet->key & 0xffffu;
    unsigned held = owner(key);
    bool repeated = (packet->modifiers & 0x20) != 0;
    if (packet->type == 16) {
        if (held <= 255 && state->owned[held]) {
            if (!repeated && !--state->owned[held]) state->repeatable[held] = false;
            packet->type = 0;
        }
    } else if (!down && packet->click == 8) {
        cancel(state);
        return;
    }
    if (down && repeated) {
        if (held > 255 || !state->owned[held]) return;
        packet->type = 0;
        if (!state->repeatable[held] || (!state->symbols && !pinyin_active(&state->pinyin))) return;
    }
    if (!down && !state->target.editor) return;
    ImeTarget target;
    if (!ime_platform_target(&state->platform, &target)) {
        if (state->target.editor) cancel(state);
        return;
    }
    if (!same_target(&state->target, &target)) {
        if (state->target.editor) cancel(state);
        if (!down || repeated) return;
        state->target = target;
        ime_platform_watch(&state->platform, &target);
    }
    if (down && key <= 255 && key != 0xaa && key != 0xab)
        key_down(state, packet, key, held);
    unsigned x, y;
    ImeLayer *status = &state->ui.status;
    if (state->target.editor && ime_platform_status(&state->platform, &x, &y)) {
        if (!down && status->visible && status->x == x && status->y == y) return;
        ime_ui_status(&state->ui, x, y, state->chinese, state->full, state->width_hint);
        state->width_hint = false;
    } else {
        if (!down && !status->visible) return;
        status->visible = false;
    }
    ImeTarget after;
    if (!state->target.editor || !ime_platform_target(&state->platform, &after) ||
        !same_target(&state->target, &after)) cancel(state);
    else ime_ui_paint(&state->ui);
}

PinyinLearning *pinyin_system_learning(void) {
    const char *error;
    struct Ime *running = resident_find(IME_ID, NKITS_BUILD_ID, sizeof(storage), &error);
    return running && running->enabled ? running->learning : NULL;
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
    if (fresh) {
        ime->phrases = &pinyin_phrases;
        ime->learning = pinyin_learning;
        for (unsigned i = 0; i < PINYIN_CLIPBOARD_ITEMS; ++i) ime->history[i] = &ime->clips[i];
        ime->platform.copied = copied;
    }
    if (ime->ready) return true;
    if (!ime_platform_open(&ime->platform, ime, cancel, error)) return false;
    if (!ime_ui_open(&ime->ui)) {
        *error = "Native input candidate display unavailable";
        return false;
    }
    ime->ready = true;
    return true;
}

static bool configure(struct Ime *state, PinyinOptions options) {
    if ((state->enabled && state->options.clipboard) != options.clipboard) {
        if (!ime_platform_clipboard(&state->platform, options.clipboard)) return false;
        clear_clipboard(state);
    }
    state->options = options;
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
                    if (!ime_platform_glyphs(&ime->platform, true))
                        error = "Text input hook conflict; restart calculator";
                    else if (!configure(ime, request->options)) {
                        if (!ime->enabled) ime_platform_glyphs(&ime->platform, false);
                        error = "Clipboard hook conflict; restart calculator";
                    }
                }
                if (!error) {
                    cancel(ime);
                    ime->chinese = true;
                    ime->full = false;
                    ime->language = request->language;
                    pinyin_phrases_load(ime->phrases, get_documents_dir());
                    pinyin_learning_load(ime->learning, get_documents_dir(), true);
                    ime->enabled = true;
                }
            } else if (request->action >= PINYIN_SYSTEM_SEND) {
                error = clipboard_request(ime, request);
            } else if (running && request->action != PINYIN_SYSTEM_QUERY) {
                cancel(ime);
                if (request->action == PINYIN_SYSTEM_DISABLE) {
                    if (ime->enabled && !ime_platform_glyphs(&ime->platform, false))
                        error = "Text input hook conflict; restart calculator";
                    if (ime->enabled && ime->options.clipboard && !ime_platform_clipboard(&ime->platform, false))
                        error = "Clipboard hook conflict; restart calculator";
                    ime->enabled = false;
                    clear_clipboard(ime);
                    ime_ui_close(&ime->ui);
                    ime->ready = false;
                } else if (request->action == PINYIN_SYSTEM_PHRASES) {
                    if (!pinyin_phrases_load(ime->phrases, get_documents_dir()))
                        error = "Could not reload personal phrases";
                    if (ime->enabled) pinyin_learning_load(ime->learning, get_documents_dir(), true);
                } else if (request->action == PINYIN_SYSTEM_CONFIGURE) {
                    if (!ime->enabled) ime->options = request->options;
                    else if (!configure(ime, request->options))
                        error = "Clipboard hook conflict; restart calculator";
                } else {
                    ime->foreground = request->action == PINYIN_SYSTEM_SUSPEND;
                    if (!ime->foreground) {
                        if (ime->enabled) {
                            pinyin_phrases_load(ime->phrases, get_documents_dir());
                            pinyin_learning_load(ime->learning, get_documents_dir(), true);
                        }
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
