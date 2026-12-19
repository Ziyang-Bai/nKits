#ifndef NCONFIG_MONITOR_H
#define NCONFIG_MONITOR_H

#include "common/ui.h"

bool monitor_init(const char **error);
bool monitor_retained(void);
void monitor_page(UiCanvas *canvas);
void resident_page(UiCanvas *canvas);

#endif
