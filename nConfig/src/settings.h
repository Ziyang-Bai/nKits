#ifndef NCONFIG_SETTINGS_H
#define NCONFIG_SETTINGS_H

#include "config.h"

bool settings_path(char path[FILENAME_MAX]);
bool settings_load(Config *cfg);
bool settings_get_flag(const Config *cfg, const char *key);

bool settings_flag(const char *key, bool *value, bool write, const char **error);
bool settings_number(const char *key, unsigned *value, bool write, const char **error);

#endif
