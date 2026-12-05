#ifndef NCONFIG_FILES_H
#define NCONFIG_FILES_H

#include <stdbool.h>
#include <stddef.h>

typedef struct {
    char *name;
    bool is_directory;
} FileItem;

typedef struct {
    FileItem *items;
    size_t count;
} FileList;

typedef enum {
    FILES_OK,
    FILES_FAILED,
    FILES_COPIED
} FilesResult;

bool files_list(const char *path, FileList *list);
void files_free(FileList *list);
bool files_read(const char *path, char **data, size_t *size, bool *exists,
                char *error, size_t capacity);
bool files_exists(const char *path, bool *exists, char *error, size_t capacity);
bool files_mkdirs(const char *path, char *error, size_t capacity);
bool files_count(const char *path, size_t *count, char *error, size_t capacity);
bool files_save(const char *path, const void *data, size_t size,
                char *error, size_t capacity);
bool files_recover(const char *path, bool restore, char *error, size_t capacity);
FilesResult files_move(const char *source, const char *destination,
                       char *error, size_t capacity);
bool files_delete(const char *path, char *error, size_t capacity);
bool files_within(const char *path, const char *root);

#endif
