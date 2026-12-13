#include "loader.h"
#include "common/browser.h"
#include "common/config_path.h"

#include <libndls.h>
#include <stdio.h>
#include <string.h>

static bool find(char *path, size_t capacity, const char *directory) {
    if (!browser_join_path(path, capacity, directory, "nedit-pinyin.tns")) return false;
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    fclose(file);
    return true;
}

bool pinyin_module_path(char *path, size_t capacity, const char *directory) {
    if (find(path, capacity, directory)) return true;
    const char *root = config_documents(get_documents_dir());
    return strcmp(directory, root) && find(path, capacity, root);
}

bool pinyin_control(const char *directory, PinyinSystemRequest *call) {
    char path[FILENAME_MAX], argument[64];
    if (!pinyin_module_path(path, sizeof(path), directory)) return false;
    call->abi = PINYIN_SYSTEM_ABI;
    call->size = sizeof(*call);
    snprintf(argument, sizeof(argument), "--nkits-system-ime=%lx", (unsigned long)(uintptr_t)call);
    char *args[] = {argument};
    return nl_exec(path, 1, args) == 0;
}
