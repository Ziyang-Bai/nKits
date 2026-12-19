#ifndef NCONFIG_FILE_TOOLS_H
#define NCONFIG_FILE_TOOLS_H

#include "quick.h"

enum FileAction {
    FILE_OPEN_WITH, FILE_SEARCH, FILE_PROPERTIES, FILE_CREATE,
    FILE_RECENT, FILE_LAUNCHER, FILE_PIN, FILE_HIDE, FILE_VIEW, FILE_FOLDERS,
    FILE_TRASH, FILE_RECYCLE
};

void file_tools(enum FileAction action, const char *path, QuickLaunch *launch);

#endif
