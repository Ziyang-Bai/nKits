#ifndef NCONFIG_SLEEP_H
#define NCONFIG_SLEEP_H

#include "common/ui.h"

bool sleep_init(const char **error);
void sleep_page(UiCanvas *canvas);

#endif
