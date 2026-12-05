#include "browser.h"

#include <dirent.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

bool browser_join_path(char *output, size_t capacity, const char *directory, const char *name) {
    size_t a = strlen(directory), b = strlen(name);
    bool slash = a && directory[a - 1] != '/';
    if (a + (slash ? 1u : 0u) + b >= capacity) return false;
    memcpy(output, directory, a);
    if (slash) output[a++] = '/';
    memcpy(output + a, name, b + 1);
    return true;
}

size_t browser_find_item(const BrowserItem *items, size_t count, const char *name) {
    for (size_t i = 0; i < count; ++i)
        if (!strcmp(items[i].name, name)) return i;
    return 0;
}

static int compare_items(const void *left, const void *right) {
    const BrowserItem *a = (const BrowserItem *)left;
    const BrowserItem *b = (const BrowserItem *)right;
    if (a->is_directory != b->is_directory) return b->is_directory - a->is_directory;
    return strcmp(a->name, b->name);
}

bool browser_load_directory(const char *directory, BrowserItem *items, size_t *count,
                            size_t path_capacity) {
    DIR *stream = opendir(directory);
    struct dirent *entry;
    *count = 0;
    if (!stream) return false;
    char full[path_capacity];
    while (*count < BROWSER_MAX_ITEMS && (entry = readdir(stream)) != NULL) {
        struct stat status;
        size_t length;
        if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, "..") ||
            !browser_join_path(full, sizeof(full), directory, entry->d_name) ||
            stat(full, &status)) continue;
        length = strlen(entry->d_name);
        if (length >= BROWSER_NAME_MAX) continue;
        memcpy(items[*count].name, entry->d_name, length + 1);
        items[*count].is_directory = S_ISDIR(status.st_mode);
        (*count)++;
    }
    closedir(stream);
    qsort(items, *count, sizeof(*items), compare_items);
    return true;
}

void browser_parent_directory(char *path, const char *root) {
    char *slash;
    if (!strcmp(path, root)) return;
    slash = strrchr(path, '/');
    if (!slash || slash == path || (size_t)(slash - path) < strlen(root)) strcpy(path, root);
    else *slash = '\0';
}

bool browser_initial_directory(char *output, size_t capacity, const char *initial,
                               const char *root) {
    struct stat status;
    size_t length;
    if (!initial || !initial[0] || stat(initial, &status)) {
        initial = root;
        if (stat(initial, &status)) return false;
    }
    length = strlen(initial);
    if (length >= capacity) return false;
    memcpy(output, initial, length + 1);
    if (!S_ISDIR(status.st_mode)) browser_parent_directory(output, root);
    return true;
}
