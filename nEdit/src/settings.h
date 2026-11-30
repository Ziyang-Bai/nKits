#ifndef NEDIT_SETTINGS_H
#define NEDIT_SETTINGS_H

#include "encoding.h"
#include <stdbool.h>

void settings_init(const char *program);
const char *settings_directory(void);
bool settings_pinyin_first(void);
bool settings_set_order(bool pinyin_first);
void settings_show(void);
bool settings_choose_encoding(TextEncoding *encoding, bool reopen);

#endif
