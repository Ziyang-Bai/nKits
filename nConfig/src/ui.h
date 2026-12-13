#ifndef NCONFIG_UI_H
#define NCONFIG_UI_H

#include <stdbool.h>

int nconfig_run(const char *self);
bool nconfig_pick_file(char *path);
void nconfig_error(const char *error);

#endif
