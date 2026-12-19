#ifndef NCONFIG_OPEN_FILE_H
#define NCONFIG_OPEN_FILE_H

#include <stdbool.h>
#include <string.h>

static inline bool program_signature(const char header[4]) {
    return !memcmp(header, "PRG", 4) || !memcmp(header, "Zehn", 4) || !memcmp(header, "bFLT", 4);
}

bool program_file(const char *path);
bool open_file(const char *path);
bool open_program(const char *program, const char *path);

#endif
