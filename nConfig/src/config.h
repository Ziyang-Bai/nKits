#ifndef NCONFIG_CONFIG_H
#define NCONFIG_CONFIG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

typedef struct {
    size_t key, key_length;
    size_t value, value_length;
    size_t start, end;
    size_t comment; /* (size_t)-1 when there is no trailing comment. */
} ConfigEntry;

typedef struct {
    char path[FILENAME_MAX];
    char *original, *text;
    size_t original_length, length;
    ConfigEntry *entries;
    size_t count, effective_count;
    bool exists, readonly;
    char error[FILENAME_MAX + 160];
} Config;

/* A readable but incompatible file loads successfully with readonly and error set. */
bool config_load(Config *cfg, const char *path);
void config_free(Config *cfg);
bool config_get(const Config *cfg, const char *key, const char **value, size_t *length);
bool config_set(Config *cfg, const char *key, const char *value);
bool config_remove(Config *cfg, const char *key);
bool config_save(Config *cfg);

/* Write without discarding the original, then restore if the live change fails. */
bool config_write(Config *cfg);
bool config_restore(Config *cfg);

bool config_key_valid(const char *key);
bool config_value_valid(const char *value);
bool config_extension_valid(const char *ext);
bool config_program_valid(const char *name);

#endif
