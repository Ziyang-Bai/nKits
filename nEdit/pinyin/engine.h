#ifndef NEDIT_PINYIN_H
#define NEDIT_PINYIN_H

#include "../src/ime.h"
#include "options.h"
#include "learning.h"

#define PINYIN_PREEDIT_SIZE (PINYIN_MAX_LETTERS * 2u + 1u)
#define PINYIN_COMMIT_BYTES (2u * PINYIN_PHRASE_BYTES + 2u)

/* nEdit can supply the character before the insertion point. Other hosts
   only provide ImeHost and use the current composition session as context. */
typedef struct {
    ImeHost host;
    uint32_t (*previous)(void *context);
    bool typography;
} PinyinEditor;

static inline bool pinyin_han(uint32_t c) {
    return c >= 0x4e00 && c <= 0x9fff;
}

static inline bool pinyin_latin(uint32_t c) {
    return (c | 32u) - 'a' < 26;
}

static inline bool pinyin_space(uint32_t left, uint32_t right) {
    return (pinyin_han(left) && pinyin_latin(right)) ||
           (pinyin_latin(left) && pinyin_han(right));
}

typedef struct {
    uint32_t boundaries;
    uint16_t options;
    unsigned char letters;
    bool personal;
} PinyinChoice;

typedef struct {
    char preedit[PINYIN_PREEDIT_SIZE];
    size_t length, letters, page;
    unsigned selected;
    PinyinChoice choices[NEDIT_IME_CANDIDATES];
    PinyinLearned combined;
    const char *next[NEDIT_IME_CANDIDATES];
    unsigned suggestions;
    bool prediction, typography;
    uint32_t previous;
} PinyinState;

static inline bool pinyin_active(const PinyinState *state) {
    return state->length || state->suggestions;
}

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
void pinyin_language(PinyinState *state);
bool pinyin_english(PinyinState *state, uint32_t character, PinyinCommit commit, void *context);
void pinyin_view(PinyinState *state, const PinyinOptions *options, ImeView *view);
/* Use the immediately preceding view; candidates are borrowed until the next lookup. */
PinyinResult pinyin_step(PinyinState *state, const ImeView *view, PinyinEvent event,
    PinyinCommit commit, void *context);
void pinyin_lookup(const char *preedit, size_t page, const PinyinOptions *options, ImeView *view);
int pinyin_run(ImeHost *host, const PinyinOptions *options);
uintptr_t pinyin_argument(int argc, char **argv);

#endif
