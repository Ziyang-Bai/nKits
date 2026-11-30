#include "engine.h"

#include <string.h>

typedef struct {
    uint32_t text, boundaries;
} PinyinWord;

typedef struct {
    uint32_t key, first, count;
} PinyinKey;

#include "dictionary.inc"

static const PinyinKey *find_key(const char *key) {
    size_t first = 0, end = sizeof(pinyin_keys) / sizeof(*pinyin_keys);
    while (first < end) {
        size_t mid = first + (end - first) / 2;
        int cmp = strcmp(key, pinyin_strings + pinyin_keys[mid].key);
        if (cmp < 0) end = mid;
        else if (cmp > 0) first = mid + 1;
        else return &pinyin_keys[mid];
    }
    return NULL;
}

static void lookup_parts(const char *key, size_t length, uint32_t boundaries, ImeView *view) {
    static char text[PINYIN_MAX_LETTERS * 3 + 1];
    const char *words[PINYIN_MAX_LETTERS];
    unsigned char parts[PINYIN_MAX_LETTERS + 1], next[PINYIN_MAX_LETTERS];
    size_t start = length, used = 0;
    memset(parts, 255, sizeof(parts));
    parts[length] = 0;
    while (start) {
        size_t end;
        --start;
        for (end = length; end > start; --end) {
            char segment[PINYIN_MAX_LETTERS + 1];
            const PinyinKey *entry;
            size_t i, count = end - start;
            uint32_t mask;
            if (parts[end] == 255 || parts[end] + 1 >= parts[start]) continue;
            memcpy(segment, key + start, count);
            segment[count] = '\0';
            entry = find_key(segment);
            if (!entry) continue;
            mask = (boundaries >> start) & (((uint32_t)1 << (count - 1)) - 1);
            for (i = entry->first; i < (size_t)entry->first + entry->count; ++i) {
                if ((pinyin_words[i].boundaries & mask) != mask) continue;
                words[start] = pinyin_strings + pinyin_words[i].text;
                parts[start] = (unsigned char)(parts[end] + 1);
                next[start] = (unsigned char)end;
                break;
            }
        }
    }
    if (parts[0] == 255) return;
    /* Prefer whole dictionary words, then longer words on equal-length paths. */
    for (start = 0; start < length; start = next[start]) {
        size_t size = strlen(words[start]);
        if (size >= sizeof(text) - used) return;
        memcpy(text + used, words[start], size);
        used += size;
    }
    text[used] = '\0';
    view->candidates[0] = text;
    view->count = 1;
    view->total = 1;
}

void pinyin_lookup(const char *preedit, size_t page, ImeView *view) {
    char key[PINYIN_MAX_LETTERS + 1];
    uint32_t boundaries = 0;
    size_t length = 0, i;
    const PinyinKey *entry;
    bool separator = true;
    memset(view, 0, sizeof(*view));
    view->preedit = preedit;
    for (i = 0; preedit[i]; ++i) {
        unsigned char c = (unsigned char)preedit[i];
        if (c == '\'') {
            if (separator) return;
            boundaries |= (uint32_t)1 << (length - 1);
            separator = true;
        } else {
            if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
            if (c < 'a' || c > 'z' || length == PINYIN_MAX_LETTERS) return;
            key[length++] = (char)c;
            separator = false;
        }
    }
    if (separator) return;
    key[length] = '\0';
    entry = find_key(key);
    if (!entry) {
        lookup_parts(key, length, boundaries, view);
        return;
    }
    for (i = entry->first; i < (size_t)entry->first + entry->count; ++i) {
        if ((pinyin_words[i].boundaries & boundaries) == boundaries) ++view->total;
    }
    if (!view->total) {
        lookup_parts(key, length, boundaries, view);
        return;
    }
    if (page > (view->total - 1) / NEDIT_IME_CANDIDATES)
        page = (view->total - 1) / NEDIT_IME_CANDIDATES;
    view->page = page;
    length = 0;
    for (i = entry->first; i < (size_t)entry->first + entry->count; ++i) {
        if ((pinyin_words[i].boundaries & boundaries) != boundaries) continue;
        if (length++ < page * NEDIT_IME_CANDIDATES) continue;
        view->candidates[view->count++] = pinyin_strings + pinyin_words[i].text;
        if (view->count == NEDIT_IME_CANDIDATES) break;
    }
}

int pinyin_run(ImeHost *host) {
    char preedit[PINYIN_PREEDIT_SIZE] = {0};
    size_t length = 0, letters = 0, page = 0;
    unsigned selected = 0;
    ImeView view;
    if (!host || host->abi != NEDIT_IME_ABI || host->size < sizeof(*host) ||
        !host->read || !host->commit || !host->forward || !host->draw) return -1;
    for (;;) {
        InputEvent event;
        unsigned choice;
        pinyin_lookup(preedit, page, &view);
        page = view.page;
        if (selected >= view.count) selected = 0;
        view.selected = selected;
        host->draw(host->context, &view);
        event = host->read(host->context);
        if (event.action == INPUT_IME_NEXT) {
            memset(&view, 0, sizeof(view));
            view.preedit = "";
            host->draw(host->context, &view);
            return 1;
        }
        if (event.action == INPUT_CHARACTER) {
            uint32_t c = event.character;
            if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
            if (c >= 'a' && c <= 'z') {
                if (letters < PINYIN_MAX_LETTERS) {
                    preedit[length++] = (char)c;
                    preedit[length] = '\0';
                    ++letters;
                    page = selected = 0;
                }
                continue;
            }
            if (c == '\'' && length && preedit[length - 1] != '\'') {
                preedit[length++] = '\'';
                preedit[length] = '\0';
                page = selected = 0;
                continue;
            }
        }
        if (!length) {
            if (!host->forward(host->context, event)) return 0;
            continue;
        }
        if (event.action == INPUT_EXIT) {
            length = letters = page = selected = 0;
            preedit[0] = '\0';
        } else if (event.action == INPUT_BACKSPACE) {
            if (preedit[--length] != '\'') --letters;
            preedit[length] = '\0';
            page = selected = 0;
        } else if (event.action == INPUT_LEFT || event.action == INPUT_PAGE_UP) {
            if (page) --page;
            selected = 0;
        } else if (event.action == INPUT_RIGHT || event.action == INPUT_PAGE_DOWN) {
            if (view.total && page < (view.total - 1) / NEDIT_IME_CANDIDATES) ++page;
            selected = 0;
        } else if (event.action == INPUT_UP) {
            if (selected) --selected;
            else if (page) {
                --page;
                selected = NEDIT_IME_CANDIDATES - 1;
            }
        } else if (event.action == INPUT_DOWN) {
            if (selected + 1 < view.count) ++selected;
            else if (view.total && page < (view.total - 1) / NEDIT_IME_CANDIDATES) {
                ++page;
                selected = 0;
            }
        } else {
            bool forward = false;
            choice = NEDIT_IME_CANDIDATES;
            if (event.action == INPUT_NEWLINE ||
                (event.action == INPUT_CHARACTER && event.character == ' ')) choice = selected;
            else if (event.action == INPUT_CHARACTER &&
                     event.character >= '1' && event.character <= '5')
                choice = (unsigned)(event.character - '1');
            else if (event.action != INPUT_CHARACTER && event.action != INPUT_NONE) {
                choice = selected;
                forward = true;
            }
            if (choice < view.count && host->commit(host->context,
                    view.candidates[choice], strlen(view.candidates[choice]))) {
                length = letters = page = selected = 0;
                preedit[0] = '\0';
                if (forward && !host->forward(host->context, event)) return 0;
            }
        }
    }
}
