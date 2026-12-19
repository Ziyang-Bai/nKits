#ifndef NCONFIG_FILES_H
#define NCONFIG_FILES_H

#include <stdbool.h>
#include <stddef.h>

#define NCONFIG_TRASH_DIR "ndless/nkits/trash"

typedef struct {
    char *name;
    bool is_directory;
} FileItem;

typedef struct {
    FileItem *items;
    size_t count;
} FileList;

bool files_list(const char *path, FileList *list);
void files_free(FileList *list);
bool files_read(const char *path, char **data, size_t *size, bool *exists,
                char *error, size_t capacity);
bool files_exists(const char *path, bool *exists, char *error, size_t capacity);
bool files_mkdirs(const char *path, char *error, size_t capacity);
bool files_save(const char *path, const void *data, size_t size,
                char *error, size_t capacity);
bool files_recover(const char *path, bool restore, char *error, size_t capacity);
bool files_delete(const char *path, char *error, size_t capacity);
bool files_within(const char *path, const char *root);

#endif
