#ifndef NCONFIG_QUICK_H
#define NCONFIG_QUICK_H

#include <stdbool.h>
#include <stdio.h>

typedef struct {
    char program[FILENAME_MAX];
    char path[FILENAME_MAX];
} QuickLaunch;

void quick_menu(bool apps, QuickLaunch *launch);
void quick_folders(const char *directory, QuickLaunch *launch);
bool quick_pin(const char *path, bool app, const char **error);
void quick_record(const char *path);

bool launcher_init(const char **error);
bool launcher_enabled(void);
bool launcher_set_enabled(bool enabled, const char **error);
bool launcher_retained(void);
void documents_launch_tools(void);

#endif
