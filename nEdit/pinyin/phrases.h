#ifndef NEDIT_PINYIN_PHRASES_H
#define NEDIT_PINYIN_PHRASES_H

#include <stdbool.h>
#include <stddef.h>

#define PINYIN_MAX_LETTERS 31u
#define PINYIN_PHRASE_BYTES (PINYIN_MAX_LETTERS * 3u)
#define PINYIN_PHRASE_LIMIT 128u
#define PINYIN_PHRASE_FILE "phrases.cfg"

typedef struct {
    char key[PINYIN_MAX_LETTERS + 1];
    char text[PINYIN_PHRASE_BYTES + 1];
} PinyinPhrase;

typedef struct {
    unsigned count;
    PinyinPhrase items[PINYIN_PHRASE_LIMIT];
} PinyinPhrases;

bool pinyin_phrases_load(PinyinPhrases *list, const char *documents);
bool pinyin_phrases_import(PinyinPhrases *list, const char *path);
bool pinyin_phrase_add(PinyinPhrases *list, PinyinPhrase phrase);
void pinyin_phrase_remove(PinyinPhrases *list, unsigned index);

#endif
