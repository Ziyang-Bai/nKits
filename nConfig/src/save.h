#ifndef NCONFIG_SAVE_H
#define NCONFIG_SAVE_H

#include <stdbool.h>

bool save_init(const char **error);
bool save_enabled(void);
const char *save_issue(void);
bool save_set_enabled(bool enabled, const char **error);
bool save_retained(void);

#endif
