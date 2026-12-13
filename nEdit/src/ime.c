#include "ime.h"
#include "text_buffer.h"
#include "nEdit/pinyin/loader.h"
#include <libndls.h>
#include <stdio.h>

bool ime_available(const char *directory) {
    char path[NEDIT_PATH_MAX];
    return pinyin_module_path(path, sizeof(path), directory);
}

bool ime_send(const char *directory, char *text, size_t length, UiLanguage language) {
    PinyinSystemRequest call = {
        .action = PINYIN_SYSTEM_SEND, .clipboard = text, .length = length, .language = language
    };
    return pinyin_control(directory, &call) && call.enabled;
}

int ime_run(const char *directory, ImeHost *host) {
    char path[NEDIT_PATH_MAX], argument[64];
    char *args[] = {argument};
    int result;
    if (!pinyin_module_path(path, sizeof(path), directory)) return -1;
    snprintf(argument, sizeof(argument), "--nedit-ime=%lx", (unsigned long)(uintptr_t)host);
    /* Ndless prepends argv[0] and keeps this synchronous caller-owned request alive. */
    result = nl_exec(path, 1, args);
    return result == 0 || result == 1 ? result : -1;
}
