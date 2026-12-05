#ifndef NKITS_CONFIG_PATH_H
#define NKITS_CONFIG_PATH_H

#include <stdbool.h>
#include <stddef.h>

/* Existing centralized settings take precedence; otherwise migrate legacy. */
bool config_path(char *output, size_t capacity, const char *documents,
                 const char *name, const char *legacy);

#endif
