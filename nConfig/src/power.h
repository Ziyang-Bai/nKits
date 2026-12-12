#ifndef NCONFIG_POWER_H
#define NCONFIG_POWER_H

#include <stdbool.h>

bool power_init(const char **error);
bool power_enabled(void);
const char *power_issue(void);
bool power_set_enabled(bool enabled, const char **error);
bool power_retained(void);

#endif
