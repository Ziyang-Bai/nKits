#include "files.h"
#include "browser.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static bool fail(char *error, size_t capacity, const char *message, const char *path) {
    if (capacity) snprintf(error, capacity, "%s: %s", message, path);
    return false;
}

static void clear_error(char *error, size_t capacity) {
    if (capacity) error[0] = '\0';
}

static bool path_valid(const char *path) {
    const char *part = path;
    size_t length = strlen(path);
    if (!length || length >= FILENAME_MAX) return false;
    if (*part == '/') part++;
    while (*part) {
        const char *end = strchr(part, '/');
        size_t size = end ? (size_t)(end - part) : strlen(part);
        if (!size || (size == 1 && part[0] == '.') ||
            (size == 2 && part[0] == '.' && part[1] == '.')) return false;
        if (!end) break;
        part = end + 1;
    }
    return true;
}

bool files_within(const char *path, const char *root) {
    size_t a, b;
    if (!path_valid(path) || !path_valid(root)) return false;
    a = strlen(path);
    b = strlen(root);
    while (a > 1 && path[a - 1] == '/') a--;
    while (b > 1 && root[b - 1] == '/') b--;
    return a >= b && !memcmp(path, root, b) &&
           (a == b || (b == 1 && root[0] == '/') || path[b] == '/');
}

static bool get_status(const char *path, struct stat *status, bool *exists,
                       char *error, size_t capacity) {
    if (!path_valid(path)) return fail(error, capacity, "Invalid path", path);
    if (!stat(path, status)) {
        *exists = true;
        return true;
    }
    if (errno != ENOENT) return fail(error, capacity, "Cannot read path", path);
    *exists = false;
    return true;
}

bool files_exists(const char *path, bool *exists, char *error, size_t capacity) {
    struct stat status;
    clear_error(error, capacity);
    return get_status(path, &status, exists, error, capacity);
}

static int compare_items(const void *left, const void *right) {
    const FileItem *a = left, *b = right;
    return strcmp(a->name, b->name);
}

void files_free(FileList *list) {
    size_t i;
    for (i = 0; i < list->count; i++) free(list->items[i].name);
    free(list->items);
    list->items = NULL;
    list->count = 0;
}

bool files_list(const char *path, FileList *list) {
    DIR *stream;
    struct dirent *entry;
    size_t allocated = 0;
    bool ok = true;
    list->items = NULL;
    list->count = 0;
    if (!path_valid(path)) { errno = ENAMETOOLONG; return false; }
    stream = opendir(path);
    if (!stream) return false;
    for (;;) {
        char full[FILENAME_MAX];
        struct stat status;
        FileItem *items;
        size_t length;
        errno = 0;
        entry = readdir(stream);
        if (!entry) { if (errno) ok = false; break; }
        if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, "..")) continue;
        if (!browser_join_path(full, sizeof(full), path, entry->d_name)) {
            errno = ENAMETOOLONG;
            ok = false;
            break;
        }
        if (stat(full, &status)) { ok = false; break; }
        if (!S_ISDIR(status.st_mode) && !S_ISREG(status.st_mode)) {
            errno = EINVAL;
            ok = false;
            break;
        }
        if (list->count == allocated) {
            size_t next = allocated ? allocated * 2 : 16;
            if (next < allocated || next > (size_t)-1 / sizeof(*items)) {
                errno = ENOMEM;
                ok = false;
                break;
            }
            items = realloc(list->items, next * sizeof(*items));
            if (!items) { ok = false; break; }
            list->items = items;
            allocated = next;
        }
        length = strlen(entry->d_name);
        list->items[list->count].name = malloc(length + 1);
        if (!list->items[list->count].name) { ok = false; break; }
        memcpy(list->items[list->count].name, entry->d_name, length + 1);
        list->items[list->count].is_directory = S_ISDIR(status.st_mode);
        list->count++;
    }
    if (closedir(stream)) ok = false;
    if (!ok) { files_free(list); return false; }
    if (list->count > 1) qsort(list->items, list->count, sizeof(*list->items), compare_items);
    return true;
}

bool files_read(const char *path, char **data, size_t *size, bool *exists,
                char *error, size_t capacity) {
    struct stat status;
    FILE *file;
    char *buffer;
    size_t used = 0, allocated;
    bool ok = true;
    *data = NULL;
    *size = 0;
    clear_error(error, capacity);
    if (!get_status(path, &status, exists, error, capacity)) return false;
    if (!*exists) {
        *data = calloc(1, 1);
        return *data != NULL || fail(error, capacity, "Out of memory", path);
    }
    if (!S_ISREG(status.st_mode)) return fail(error, capacity, "Not a file", path);
    if (status.st_size < 0 || (unsigned long long)status.st_size > (size_t)-1 - 2)
        return fail(error, capacity, "Cannot read file", path);
    allocated = (size_t)status.st_size + 1;
    file = fopen(path, "rb");
    if (!file) return fail(error, capacity, "Cannot open file", path);
    buffer = malloc(allocated + 1);
    if (!buffer) ok = false;
    while (ok) {
        size_t count;
        if (used == allocated) {
            char *next;
            if (allocated > ((size_t)-1 - 1) / 2) { ok = false; break; }
            allocated *= 2;
            next = realloc(buffer, allocated + 1);
            if (!next) { ok = false; break; }
            buffer = next;
        }
        count = fread(buffer + used, 1, allocated - used, file);
        used += count;
        if (ferror(file)) { ok = false; break; }
        if (feof(file)) break;
        if (!count) { ok = false; break; }
    }
    if (fclose(file)) ok = false;
    if (!ok) {
        free(buffer);
        return fail(error, capacity, "Cannot read file", path);
    }
    buffer[used] = '\0';
    *data = buffer;
    *size = used;
    return true;
}

bool files_mkdirs(const char *path, char *error, size_t capacity) {
    char full[FILENAME_MAX];
    size_t i, length = strlen(path);
    clear_error(error, capacity);
    if (!path_valid(path)) return fail(error, capacity, "Invalid path", path);
    memcpy(full, path, length + 1);
    while (length > 1 && full[length - 1] == '/') full[--length] = '\0';
    for (i = 1; i <= length; i++) {
        struct stat status;
        bool exists;
        char saved;
        if (full[i] != '/' && full[i] != '\0') continue;
        saved = full[i];
        full[i] = '\0';
        if (!get_status(full, &status, &exists, error, capacity)) return false;
        if (exists && !S_ISDIR(status.st_mode)) return fail(error, capacity, "Not a directory", full);
        if (!exists && mkdir(full, 0777)) return fail(error, capacity, "Cannot create directory", full);
        full[i] = saved;
    }
    return true;
}

static bool join(char *output, const char *directory, const char *name,
                 char *error, size_t capacity) {
    if (browser_join_path(output, FILENAME_MAX, directory, name)) return true;
    return fail(error, capacity, "Path too long", directory);
}

static bool count_tree(const char *path, size_t *count, char *error, size_t capacity) {
    struct stat status;
    bool exists;
    FileList list;
    size_t i;
    if (!get_status(path, &status, &exists, error, capacity)) return false;
    if (!exists) return fail(error, capacity, "Missing source", path);
    if (S_ISREG(status.st_mode)) {
        if (*count == (size_t)-1) return fail(error, capacity, "Too many files", path);
        (*count)++;
        return true;
    }
    if (!S_ISDIR(status.st_mode)) return fail(error, capacity, "Not a file or directory", path);
    if (!files_list(path, &list)) return fail(error, capacity, "Cannot read directory", path);
    for (i = 0; i < list.count; i++) {
        char full[FILENAME_MAX];
        if (!join(full, path, list.items[i].name, error, capacity) ||
            !count_tree(full, count, error, capacity)) {
            files_free(&list);
            return false;
        }
    }
    files_free(&list);
    return true;
}

bool files_count(const char *path, size_t *count, char *error, size_t capacity) {
    clear_error(error, capacity);
    *count = 0;
    return count_tree(path, count, error, capacity);
}

static bool same_files(const char *source, const char *destination,
                       char *error, size_t capacity) {
    unsigned char a[1024], b[1024];
    FILE *left = fopen(source, "rb"), *right;
    bool ok = true;
    if (!left) return fail(error, capacity, "Cannot verify file", source);
    right = fopen(destination, "rb");
    if (!right) {
        fclose(left);
        return fail(error, capacity, "Cannot verify file", destination);
    }
    for (;;) {
        size_t x = fread(a, 1, sizeof(a), left);
        size_t y = fread(b, 1, sizeof(b), right);
        if (ferror(left) || ferror(right) || x != y || memcmp(a, b, x)) { ok = false; break; }
        if (feof(left) && feof(right)) break;
        if (!x || !y) { ok = false; break; }
    }
    if (fclose(left)) ok = false;
    if (fclose(right)) ok = false;
    return ok || fail(error, capacity, "File verification failed", destination);
}

static bool copy_file(const char *source, const char *destination, bool *created,
                      char *error, size_t capacity) {
    unsigned char buffer[1024];
    FILE *input = fopen(source, "rb"), *output;
    bool ok = true;
    if (created) *created = false;
    if (!input) return fail(error, capacity, "Cannot open file", source);
    output = fopen(destination, "wb");
    if (!output) {
        fclose(input);
        return fail(error, capacity, "Cannot write file", destination);
    }
    if (created) *created = true;
    for (;;) {
        size_t count = fread(buffer, 1, sizeof(buffer), input);
        if (count && fwrite(buffer, 1, count, output) != count) { ok = false; break; }
        if (ferror(input)) { ok = false; break; }
        if (feof(input)) break;
        if (!count) { ok = false; break; }
    }
    if (fflush(output)) ok = false;
    if (fclose(output)) ok = false;
    if (fclose(input)) ok = false;
    if (!ok) return fail(error, capacity, "Cannot copy file", destination);
    return same_files(source, destination, error, capacity);
}

static bool verify_data(const char *path, const void *data, size_t size,
                        char *error, size_t capacity) {
    unsigned char buffer[1024];
    const unsigned char *bytes = data;
    FILE *file = fopen(path, "rb");
    size_t used = 0;
    bool ok = true;
    if (!file) return fail(error, capacity, "Cannot verify file", path);
    while (used < size) {
        size_t count = size - used;
        if (count > sizeof(buffer)) count = sizeof(buffer);
        if (fread(buffer, 1, count, file) != count || memcmp(buffer, bytes + used, count)) {
            ok = false;
            break;
        }
        used += count;
    }
    if (ok && (fread(buffer, 1, 1, file) != 0 || !feof(file))) ok = false;
    if (ferror(file)) ok = false;
    if (fclose(file)) ok = false;
    return ok || fail(error, capacity, "File verification failed", path);
}

static bool write_data(const char *path, const void *data, size_t size,
                       char *error, size_t capacity) {
    FILE *file = fopen(path, "wb");
    bool ok;
    if (!file) return fail(error, capacity, "Cannot write file", path);
    ok = !size || fwrite(data, 1, size, file) == size;
    if (fflush(file)) ok = false;
    if (fclose(file)) ok = false;
    if (!ok) return fail(error, capacity, "Cannot write file", path);
    return verify_data(path, data, size, error, capacity);
}

static bool helper_paths(const char *path, char *temporary, char *backup,
                         char *error, size_t capacity) {
    size_t length = strlen(path);
    if (!path_valid(path) || length + sizeof(".nconfig.backup") > FILENAME_MAX)
        return fail(error, capacity, "Path too long", path);
    memcpy(temporary, path, length);
    strcpy(temporary + length, ".nconfig.tmp");
    memcpy(backup, path, length);
    strcpy(backup + length, ".nconfig.backup");
    return true;
}

static bool parent_directory(const char *path, char *parent) {
    char *slash;
    strcpy(parent, path);
    slash = strrchr(parent, '/');
    if (!slash) { strcpy(parent, "."); return true; }
    if (slash == parent) slash[1] = '\0';
    else *slash = '\0';
    return true;
}

static bool remove_helper(const char *path, char *error, size_t capacity) {
    struct stat status;
    bool exists;
    if (!get_status(path, &status, &exists, error, capacity)) return false;
    if (!exists) return true;
    if (!S_ISREG(status.st_mode)) return fail(error, capacity, "Not a recovery file", path);
    if (remove(path)) return fail(error, capacity, "Cannot clear recovery file", path);
    return true;
}

bool files_save(const char *path, const void *data, size_t size,
                char *error, size_t capacity) {
    char temporary[FILENAME_MAX], backup[FILENAME_MAX], parent[FILENAME_MAX];
    struct stat status;
    bool exists, helper_exists;
    clear_error(error, capacity);
    if (!helper_paths(path, temporary, backup, error, capacity) ||
        !get_status(path, &status, &exists, error, capacity)) return false;
    if (exists && !S_ISREG(status.st_mode)) return fail(error, capacity, "Not a file", path);
    if (!files_exists(temporary, &helper_exists, error, capacity)) return false;
    if (helper_exists) return fail(error, capacity, "Recovery file exists", temporary);
    if (!files_exists(backup, &helper_exists, error, capacity)) return false;
    if (helper_exists) return fail(error, capacity, "Recovery file exists", backup);
    parent_directory(path, parent);
    if (strcmp(parent, ".") && !files_mkdirs(parent, error, capacity)) return false;
    if (!write_data(temporary, data, size, error, capacity)) return false;
    if (exists && !copy_file(path, backup, NULL, error, capacity)) {
        char cleanup[FILENAME_MAX + 160];
        if (!remove_helper(backup, cleanup, sizeof(cleanup)))
            return fail(error, capacity, "Backup failed; incomplete recovery file", backup);
        return false;
    }
    if (!copy_file(temporary, path, NULL, error, capacity)) {
        if (exists) {
            if (!copy_file(backup, path, NULL, error, capacity))
                return fail(error, capacity, "Save and restore failed; backup", backup);
            return fail(error, capacity, "Save failed; original restored", path);
        }
        if (remove(path) && errno != ENOENT)
            return fail(error, capacity, "Save failed; incomplete file remains", path);
        return fail(error, capacity, "Save failed", path);
    }
    if (!remove_helper(temporary, error, capacity)) return true;
    if (exists && !remove_helper(backup, error, capacity)) return true;
    return true;
}

bool files_recover(const char *path, bool restore, char *error, size_t capacity) {
    char temporary[FILENAME_MAX], backup[FILENAME_MAX];
    struct stat status;
    bool exists;
    clear_error(error, capacity);
    if (!helper_paths(path, temporary, backup, error, capacity)) return false;
    if (restore) {
        char *data;
        size_t size;
        if (!files_read(backup, &data, &size, &exists, error, capacity)) return false;
        if (!exists) { free(data); return fail(error, capacity, "Missing backup", backup); }
        if (!get_status(path, &status, &exists, error, capacity)) { free(data); return false; }
        if (exists && !S_ISREG(status.st_mode)) {
            free(data);
            return fail(error, capacity, "Not a file", path);
        }
        /* Read and close the entire backup before touching the current file. */
        if (!write_data(path, data, size, error, capacity)) {
            free(data);
            return fail(error, capacity, "Restore failed; backup retained", backup);
        }
        free(data);
    }
    if (!remove_helper(temporary, error, capacity)) return false;
    return remove_helper(backup, error, capacity);
}

static bool delete_tree(const char *path, char *error, size_t capacity) {
    struct stat status;
    FileList list;
    bool exists;
    size_t i;
    if (!get_status(path, &status, &exists, error, capacity)) return false;
    if (!exists) return fail(error, capacity, "Missing source", path);
    if (S_ISREG(status.st_mode)) {
        if (remove(path)) return fail(error, capacity, "Cannot delete file", path);
        return true;
    }
    if (!S_ISDIR(status.st_mode)) return fail(error, capacity, "Not a file or directory", path);
    if (!files_list(path, &list)) return fail(error, capacity, "Cannot read directory", path);
    for (i = 0; i < list.count; i++) {
        char full[FILENAME_MAX];
        if (!join(full, path, list.items[i].name, error, capacity) ||
            !delete_tree(full, error, capacity)) {
            files_free(&list);
            return false;
        }
    }
    files_free(&list);
    if (rmdir(path)) return fail(error, capacity, "Cannot delete directory", path);
    return true;
}

bool files_delete(const char *path, char *error, size_t capacity) {
    clear_error(error, capacity);
    return delete_tree(path, error, capacity);
}

static bool preflight(const char *source, const char *destination,
                      char *error, size_t capacity) {
    struct stat status;
    FileList list;
    bool exists;
    size_t i;
    if (!get_status(source, &status, &exists, error, capacity)) return false;
    if (!exists) return fail(error, capacity, "Missing source", source);
    if (S_ISREG(status.st_mode)) {
        FILE *file = fopen(source, "rb");
        if (!file) return fail(error, capacity, "Cannot open file", source);
        if (fclose(file)) return fail(error, capacity, "Cannot close file", source);
        return true;
    }
    if (!S_ISDIR(status.st_mode)) return fail(error, capacity, "Not a file or directory", source);
    if (!files_list(source, &list)) return fail(error, capacity, "Cannot read directory", source);
    for (i = 0; i < list.count; i++) {
        char from[FILENAME_MAX], to[FILENAME_MAX];
        if (!join(from, source, list.items[i].name, error, capacity) ||
            !join(to, destination, list.items[i].name, error, capacity) ||
            !preflight(from, to, error, capacity)) {
            files_free(&list);
            return false;
        }
    }
    files_free(&list);
    return true;
}

static bool copy_tree(const char *source, const char *destination, bool *created,
                      char *error, size_t capacity) {
    struct stat status;
    FileList list;
    bool exists;
    size_t i;
    *created = false;
    if (!get_status(source, &status, &exists, error, capacity)) return false;
    if (!exists) return fail(error, capacity, "Missing source", source);
    if (S_ISREG(status.st_mode))
        return copy_file(source, destination, created, error, capacity);
    if (!S_ISDIR(status.st_mode)) return fail(error, capacity, "Not a file or directory", source);
    if (mkdir(destination, 0777)) return fail(error, capacity, "Cannot create directory", destination);
    *created = true;
    if (!files_list(source, &list)) return fail(error, capacity, "Cannot read directory", source);
    for (i = 0; i < list.count; i++) {
        char from[FILENAME_MAX], to[FILENAME_MAX];
        bool child_created;
        if (!join(from, source, list.items[i].name, error, capacity) ||
            !join(to, destination, list.items[i].name, error, capacity) ||
            !copy_tree(from, to, &child_created, error, capacity)) {
            files_free(&list);
            return false;
        }
    }
    files_free(&list);
    return true;
}

FilesResult files_move(const char *source, const char *destination,
                       char *error, size_t capacity) {
    char parent[FILENAME_MAX], cleanup[FILENAME_MAX + 160];
    struct stat status;
    bool exists, created;
    clear_error(error, capacity);
    if (!path_valid(source) || !path_valid(destination)) {
        fail(error, capacity, "Invalid path", !path_valid(source) ? source : destination);
        return FILES_FAILED;
    }
    if (files_within(destination, source)) {
        fail(error, capacity, "Destination is inside source", destination);
        return FILES_FAILED;
    }
    if (!get_status(destination, &status, &exists, error, capacity)) return FILES_FAILED;
    if (exists) { fail(error, capacity, "Destination exists", destination); return FILES_FAILED; }
    parent_directory(destination, parent);
    if (stat(parent, &status) || !S_ISDIR(status.st_mode)) {
        fail(error, capacity, "Cannot read destination directory", parent);
        return FILES_FAILED;
    }
    if (!preflight(source, destination, error, capacity)) return FILES_FAILED;
    if (!copy_tree(source, destination, &created, error, capacity)) {
        if (created && !delete_tree(destination, cleanup, sizeof(cleanup)))
            fail(error, capacity, "Copy failed; destination cleanup incomplete", destination);
        return FILES_FAILED;
    }
    if (!delete_tree(source, error, capacity)) return FILES_COPIED;
    return FILES_OK;
}
