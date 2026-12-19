#include "phrases.h"
#include "../src/utf8.h"
#include "../../common/browser.h"
#include "../../common/config_path.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

void pinyin_phrase_remove(PinyinPhrases *list, unsigned index) {
    --list->count;
    memmove(list->items + index, list->items + index + 1,
            (list->count - index) * sizeof(*list->items));
}

static bool insert(PinyinPhrases *list, PinyinPhrase *phrase, bool first) {
    if (!phrase->key[0] || !phrase->text[0]) return false;
    for (char *p = phrase->key; *p; ++p) {
        if (*p >= 'A' && *p <= 'Z') *p += 'a' - 'A';
        if (*p < 'a' || *p > 'z') return false;
    }
    size_t length = strlen(phrase->text);
    if (strspn(phrase->text, " ") == length) return false;
    for (size_t i = 0; i < length;) {
        uint32_t value;
        int bytes = decode_utf8((const uint8_t *)phrase->text + i, length - i, &value);
        if (bytes <= 0 || value < 32 || value == 127) return false;
        i += bytes;
    }
    for (unsigned i = 0; i < list->count; ++i) {
        if (!strcmp(phrase->key, list->items[i].key) && !strcmp(phrase->text, list->items[i].text)) {
            if (!first || !i) return true;
            pinyin_phrase_remove(list, i);
            break;
        }
    }
    if (list->count == PINYIN_PHRASE_LIMIT) return false;
    if (first) memmove(list->items + 1, list->items, list->count * sizeof(*list->items));
    list->items[first ? 0 : list->count] = *phrase;
    ++list->count;
    return true;
}

bool pinyin_phrase_add(PinyinPhrases *list, PinyinPhrase phrase) {
    return insert(list, &phrase, true);
}

static bool read_phrases(PinyinPhrases *list, FILE *file) {
    char row[sizeof(PinyinPhrase) + 5];
    size_t length = 0;
    bool first = true;
    for (;;) {
        int c = fgetc(file);
        if (c != '\n' && c != EOF) {
            if (!c || length == sizeof(row) - 1) return false;
            row[length++] = (char)c;
            continue;
        }
        if (first && length >= 3 && !memcmp(row, "\xef\xbb\xbf", 3)) {
            length -= 3;
            memmove(row, row + 3, length);
        }
        first = false;
        if (length && row[length - 1] == '\r') --length;
        if (length) {
            row[length] = '\0';
            char *tab = strchr(row, '\t');
            if (!tab || tab - row > (int)PINYIN_MAX_LETTERS || strlen(tab + 1) > PINYIN_PHRASE_BYTES)
                return false;
            *tab = '\0';
            PinyinPhrase phrase = {0};
            strcpy(phrase.key, row);
            strcpy(phrase.text, tab + 1);
            if (!insert(list, &phrase, false)) return false;
            length = 0;
        }
        if (c == EOF) return !ferror(file);
    }
}

static bool load(PinyinPhrases *list, const char *path, bool optional) {
    FILE *file = fopen(path, "rb");
    if (!file) return optional && errno == ENOENT;
    unsigned count = list->count;
    bool ok = read_phrases(list, file);
    if (fclose(file)) ok = false;
    if (!ok) list->count = count;
    return ok;
}

bool pinyin_phrases_import(PinyinPhrases *list, const char *path) {
    return load(list, path, false);
}

bool pinyin_phrases_load(PinyinPhrases *list, const char *documents) {
    char path[FILENAME_MAX];
    list->count = 0;
    return browser_join_path(path, sizeof(path), config_documents(documents),
                             "ndless/nkits/" PINYIN_PHRASE_FILE) && load(list, path, true);
}
