#ifndef NKITS_CONFIG_PATH_H
#define NKITS_CONFIG_PATH_H

#include <stdbool.h>
#include <stddef.h>

/* Settings and bundled data use physical documents even when the explorer exposes /. */
const char *config_documents(const char *documents);

/* Existing centralized settings take precedence; otherwise migrate legacy. */
bool config_path(char *output, size_t capacity, const char *documents,
                 const char *name, const char *legacy);

#endif
