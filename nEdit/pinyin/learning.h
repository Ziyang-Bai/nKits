#ifndef NEDIT_PINYIN_LEARNING_H
#define NEDIT_PINYIN_LEARNING_H

#include "phrases.h"
#include <stdint.h>
#include <stdio.h>

#define PINYIN_LEARNING_FILE "pinyin.learn"
#define PINYIN_LEARN_ABBREVIATION (1u << 8)

typedef struct {
    PinyinPhrase phrase;
    uint16_t options;
    uint32_t boundaries;
} PinyinLearned;

typedef struct {
    PinyinLearned items[PINYIN_PHRASE_LIMIT];
    unsigned count, records;
    bool resident;
    char path[FILENAME_MAX];
} PinyinLearning;

extern PinyinLearning *pinyin_learning;
PinyinLearning *pinyin_system_learning(void);

void pinyin_learning_load(PinyinLearning *learning, const char *documents, bool resident);
void pinyin_forget(PinyinLearning *learning, unsigned index);
void pinyin_learn(const PinyinLearned *word);

#endif
