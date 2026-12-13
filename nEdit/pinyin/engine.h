#ifndef NEDIT_PINYIN_H
#define NEDIT_PINYIN_H

#include "../src/ime.h"
#include "options.h"
#include "phrases.h"

#define PINYIN_PREEDIT_SIZE (PINYIN_MAX_LETTERS * 2u + 1u)

typedef struct {
    char preedit[PINYIN_PREEDIT_SIZE];
    size_t length, letters, page;
    unsigned selected;
} PinyinState;

typedef enum {
    PINYIN_ACTION_NONE,
    PINYIN_ACTION_TEXT,
    PINYIN_ACTION_NEXT,
    PINYIN_ACTION_EXIT,
    PINYIN_ACTION_BACKSPACE,
    PINYIN_ACTION_LEFT,
    PINYIN_ACTION_RIGHT,
    PINYIN_ACTION_UP,
    PINYIN_ACTION_DOWN,
    PINYIN_ACTION_NEWLINE,
    PINYIN_ACTION_COMMAND
} PinyinAction;

typedef struct {
    PinyinAction action;
    uint32_t character;
} PinyinEvent;

typedef enum {
    PINYIN_CONSUMED,
    PINYIN_FORWARD,
    PINYIN_NEXT
} PinyinResult;

typedef bool (*PinyinCommit)(void *context, const char *text, size_t length);

extern PinyinPhrases pinyin_phrases;

void pinyin_reset(PinyinState *state);
void pinyin_view(PinyinState *state, const PinyinOptions *options, ImeView *view);
/* Use the immediately preceding view; candidates are borrowed until the next lookup. */
PinyinResult pinyin_step(PinyinState *state, const ImeView *view, PinyinEvent event,
    PinyinCommit commit, void *context);
void pinyin_lookup(const char *preedit, size_t page, const PinyinOptions *options, ImeView *view);
int pinyin_run(ImeHost *host, const PinyinOptions *options);
uintptr_t pinyin_argument(int argc, char **argv);

#endif
