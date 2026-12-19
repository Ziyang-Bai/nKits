#ifndef NCONFIG_DRAG_H
#define NCONFIG_DRAG_H

#include <stdbool.h>

bool drag_init(const char **error);
bool drag_enabled(void);
bool drag_set_enabled(bool enabled, const char **error);

#endif
