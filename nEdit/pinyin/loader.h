#ifndef NEDIT_PINYIN_LOADER_H
#define NEDIT_PINYIN_LOADER_H

#include <stdbool.h>
#include <stddef.h>
#include "system.h"

bool pinyin_module_path(char *path, size_t capacity, const char *directory);
bool pinyin_control(const char *directory, PinyinSystemRequest *call);

#endif
