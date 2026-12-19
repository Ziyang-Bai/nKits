#ifndef NCONFIG_AUTOSAVE_H
#define NCONFIG_AUTOSAVE_H

#include "common/ui.h"

bool autosave_init(const char **error);
bool autosave_retained(void);
void autosave_page(UiCanvas *canvas);

#endif
