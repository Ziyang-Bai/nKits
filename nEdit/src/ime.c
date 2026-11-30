#include "ime.h"
#include "text_buffer.h"
#include <libndls.h>
#include <stdio.h>

static bool module_path(const char *directory, char path[NEDIT_PATH_MAX]) {
    int length = snprintf(path, NEDIT_PATH_MAX, "%s/nedit-pinyin.tns", directory);
    return length >= 0 && length < (int)NEDIT_PATH_MAX;
}

bool ime_available(const char *directory) {
    char path[NEDIT_PATH_MAX];
    FILE *file;
    if (!module_path(directory, path) || !(file = fopen(path, "rb"))) return false;
    fclose(file);
    return true;
}

int ime_run(const char *directory, ImeHost *host) {
    char path[NEDIT_PATH_MAX], argument[64];
    char *args[] = {argument};
    int result;
    if (!module_path(directory, path)) return -1;
    snprintf(argument, sizeof(argument), "--nedit-ime=%lx", (unsigned long)(uintptr_t)host);
    /* Ndless prepends argv[0] and keeps this synchronous caller-owned request alive. */
    result = nl_exec(path, 1, args);
    return result == 0 || result == 1 ? result : -1;
}
