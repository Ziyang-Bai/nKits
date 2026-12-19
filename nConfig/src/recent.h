#ifndef NCONFIG_RECENT_H
#define NCONFIG_RECENT_H

#include <stdbool.h>

bool recent_init(const char **error);
bool recent_enabled(void);
bool recent_retained(void);
bool recent_set_enabled(bool enabled, const char **error);

#endif
