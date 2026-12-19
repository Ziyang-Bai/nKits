#ifndef NCONFIG_IME_H
#define NCONFIG_IME_H

#include <stdbool.h>
#include "nEdit/pinyin/options.h"
#include "nEdit/pinyin/learning.h"

bool ime_init(const char **error);
bool ime_enabled(void);
const char *ime_issue(void);
bool ime_set_enabled(bool enabled, const char **error);
const PinyinOptions *ime_options(void);
bool ime_set_options(PinyinOptions value, const char **error);
bool ime_save_phrases(const PinyinPhrases *list, const char **error);
bool ime_export_phrases(const PinyinPhrases *list, const char *path, const char **error);
bool ime_save_learning(const PinyinLearning *learning, const char **error);
bool ime_selection(char *text, size_t capacity);
/* Resume only after the foreground UI has released its keys and redrawn the OS. */
void ime_foreground(bool foreground);

#endif
