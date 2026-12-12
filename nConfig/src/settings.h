#ifndef NCONFIG_SETTINGS_H
#define NCONFIG_SETTINGS_H

#include <stdbool.h>

bool settings_flag(const char *key, bool *value, bool write, const char **error);

#endif
