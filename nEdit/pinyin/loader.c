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
