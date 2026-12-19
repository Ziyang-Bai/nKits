#ifndef NCONFIG_TOUCH_RATE_H
#define NCONFIG_TOUCH_RATE_H

#include <stdbool.h>

bool touch_rate_init(const char **error);
bool touch_rate_enabled(void);
bool touch_rate_set_enabled(bool enabled, const char **error);

#endif
