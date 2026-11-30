#ifndef NEDIT_PINYIN_H
#define NEDIT_PINYIN_H

#include "../src/ime.h"

#define PINYIN_MAX_LETTERS 31u
#define PINYIN_PREEDIT_SIZE (PINYIN_MAX_LETTERS * 2u + 1u)

void pinyin_lookup(const char *preedit, size_t page, ImeView *view);
int pinyin_run(ImeHost *host);
uintptr_t pinyin_argument(int argc, char **argv);

#endif
