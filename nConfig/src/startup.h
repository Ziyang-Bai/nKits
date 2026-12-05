#ifndef NCONFIG_STARTUP_H
#define NCONFIG_STARTUP_H

#include "files.h"
#include <stdio.h>

typedef struct {
    char documents[FILENAME_MAX];
    char active[FILENAME_MAX];
    char disabled[FILENAME_MAX];
    char self[FILENAME_MAX];
    char error[FILENAME_MAX + 160];
} Startup;

bool startup_init(Startup *startup, const char *documents, const char *self);
bool startup_protected(const Startup *startup, const char *path);
FilesResult startup_add(Startup *startup, const char *source, const char *active_directory);
FilesResult startup_toggle(Startup *startup, const char *source);
FilesResult startup_out(Startup *startup, const char *source, const char *directory);
bool startup_delete(Startup *startup, const char *path);

#endif
