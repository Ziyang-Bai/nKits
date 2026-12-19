#ifndef NKITS_BROWSER_H
#define NKITS_BROWSER_H

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#define BROWSER_MAX_ITEMS 128
#define BROWSER_NAME_MAX 128

typedef struct {
    char name[BROWSER_NAME_MAX];
    bool is_directory;
} BrowserItem;

static inline const char *browser_base_name(const char *path) {
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

bool browser_join_path(char *output, size_t capacity, const char *directory, const char *name);
bool browser_load_directory(const char *directory, BrowserItem *items, size_t *count,
                            size_t path_capacity);
size_t browser_find_item(const BrowserItem *items, size_t count, const char *name);
void browser_parent_directory(char *path, const char *root);
bool browser_initial_directory(char *output, size_t capacity, const char *initial,
                               const char *root);

#endif
