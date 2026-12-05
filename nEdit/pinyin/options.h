#ifndef NEDIT_PINYIN_OPTIONS_H
#define NEDIT_PINYIN_OPTIONS_H

#include <stdbool.h>
#include <stdint.h>

#define PINYIN_FUZZY_COUNT 8u
#define PINYIN_ABBREVIATION_KEY "pinyin_abbreviation"

enum {
    PINYIN_FUZZY_Z_ZH = 1u << 0,
    PINYIN_FUZZY_C_CH = 1u << 1,
    PINYIN_FUZZY_S_SH = 1u << 2,
    PINYIN_FUZZY_N_L = 1u << 3,
    PINYIN_FUZZY_F_H = 1u << 4,
    PINYIN_FUZZY_AN_ANG = 1u << 5,
    PINYIN_FUZZY_EN_ENG = 1u << 6,
    PINYIN_FUZZY_IN_ING = 1u << 7
};

typedef struct {
    bool abbreviation;
    uint32_t fuzzy;
} PinyinOptions;

typedef struct {
    uint32_t flag;
    const char *first, *second, *key;
} PinyinFuzzyPair;

extern const PinyinFuzzyPair pinyin_fuzzy_pairs[PINYIN_FUZZY_COUNT];

#endif
