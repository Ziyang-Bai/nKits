#ifndef NCONFIG_BATTERY_H
#define NCONFIG_BATTERY_H

#include "common/ui.h"

bool battery_init(const char **error);
bool battery_enabled(void);
bool battery_retained(void);
bool battery_set_enabled(bool enabled, const char **error);
void battery_page(UiCanvas *canvas);

#endif
