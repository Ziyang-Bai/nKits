#ifndef NCONFIG_DOCUMENTS_H
#define NCONFIG_DOCUMENTS_H

#include <stdbool.h>

bool documents_init(const char **error);
bool documents_enabled(void);
bool documents_retained(void);
bool documents_set_enabled(bool enabled, const char **error);
bool documents_recycle_enabled(void);
bool documents_set_recycle(bool enabled, const char **error);

#endif
