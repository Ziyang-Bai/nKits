#include "trash.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static const char marker[] = "nUSB trash 1";

/* Only the original path is variable length. Keep both leaves short even
   when the original name already fills the volume's name limit. */
typedef struct {
    char tag[sizeof(marker)];
    char payload[13];
    char type;
    char original[STORAGE_PATH_MAX];
} Record;

static FsResult write_new(const StorageLocation *path, const void *data, uint32_t size) {
    StorageFile *file;
    uint32_t actual;
    FsResult result = storage_open(path, FS_OPEN_WRITE | FS_OPEN_CREATE | FS_OPEN_EXCLUSIVE, &file);
    if (result != FS_OK) return result;
    result = storage_write(file, data, size, &actual);
    if (result == FS_OK && actual != size) result = FS_NO_SPACE;
    if (result == FS_OK) result = storage_sync(file);
    FsResult closed = storage_close(file);
    if (result == FS_OK) result = closed;
    if (result != FS_OK) storage_unlink(path);
    return result;
}

static FsResult read_record(const StorageLocation *path, void *data, uint32_t capacity, uint32_t *size) {
    FsEntry entry;
    StorageFile *file;
    FsResult result = storage_stat(path, &entry);
    if (result != FS_OK) return result;
    if (entry.is_directory || entry.size > capacity ||
        strcasecmp(entry.name, strrchr(path->path, '/') + 1)) return FS_NOT_FOUND;
    result = storage_open(path, FS_OPEN_READ, &file);
    if (result != FS_OK) return result;
    result = storage_read(file, data, (uint32_t)entry.size, size);
    if (result == FS_OK && *size != entry.size) result = FS_IO_ERROR;
    FsResult closed = storage_close(file);
    return result == FS_OK ? closed : result;
}

static FsResult trash_root(StorageKind kind, StorageLocation *root, bool create) {
    StorageLocation tag;
    FsEntry entry;
    char data[sizeof(marker)];
    uint32_t size;
    FsResult result = storage_location(root, kind, kind == STORAGE_USB ?
                                       "0:/" TRASH_NAME : "/documents/" TRASH_NAME);
    if (result != FS_OK) return result;
    result = storage_join(&tag, root, "NUSB.ID");
    if (result != FS_OK) return result;
    result = storage_stat(root, &entry);
    if (result == FS_NOT_FOUND && create) {
        result = storage_mkdir(root);
        if (result != FS_OK) return result;
        result = write_new(&tag, marker, sizeof(marker));
        if (result != FS_OK) storage_unlink(root);
        return result;
    }
    if (result != FS_OK) return result;
    if (entry.is_directory && !strcasecmp(entry.name, TRASH_NAME)) {
        result = read_record(&tag, data, sizeof(data), &size);
        if (result == FS_OK && size == sizeof(marker) && !memcmp(data, marker, size))
            return create && (entry.attributes & 1) ? FS_DENIED : FS_OK;
        if (result != FS_OK && result != FS_NOT_FOUND) return result;
    }
    return create ? FS_EXISTS : FS_NOT_FOUND;
}

FsResult trash_owned(StorageKind kind, bool *owned) {
    StorageLocation root;
    if (!owned) return FS_INVALID_ARGUMENT;
    FsResult result = trash_root(kind, &root, false);
    *owned = result == FS_OK;
    return result == FS_NOT_FOUND ? FS_OK : result;
}

static FsResult original_path(StorageLocation *out, StorageKind kind, const char *path) {
    FsResult result = storage_location(out, kind, path);
    if (result != FS_OK) return result;
    if (storage_is_root(out) || strcmp(out->path, path)) return FS_DENIED;
    char *start = out->path + (kind == STORAGE_USB ? 3 : 11);
    for (char *p = start; p;) {
        char *end = strchr(p, '/');
        if (end) *end = 0;
        result = storage_validate_name(p);
        if (result != FS_OK) return result;
        if (p == start && !strcasecmp(p, TRASH_NAME)) return FS_DENIED;
        if (end) *end++ = '/';
        p = end;
    }
    return FS_OK;
}

static uint32_t file_id(const char *name, const char *suffix) {
    if (strspn(name, "0123456789ABCDEF") != 8 || strcmp(name + 8, suffix)) return 0;
    return (uint32_t)strtoul(name, NULL, 16);
}

static FsResult next_id(const StorageLocation *root, uint32_t *id) {
    StorageDir *dir;
    FsEntry entry;
    bool end;
    uint32_t last = 0;
    FsResult result = storage_opendir(root, &dir);
    if (result != FS_OK) return result;
    while ((result = storage_next(dir, &entry, &end)) == FS_OK && !end) {
        uint32_t n = file_id(entry.name, ".INF");
        if (!n) n = file_id(entry.name, ".DEL");
        if (n > last) last = n;
    }
    storage_closedir(dir);
    if (result != FS_OK) return result;
    if (last == UINT32_MAX) return FS_NO_SPACE;
    *id = last + 1;
    return FS_OK;
}

static FsResult slot(const StorageLocation *root, uint32_t id, StorageLocation *info,
                     StorageLocation *payload) {
    char name[13];
    snprintf(name, sizeof(name), "%08lX.INF", (unsigned long)id);
    FsResult result = storage_join(info, root, name);
    if (result != FS_OK) return result;
    strcpy(name + 8, ".DEL");
    return storage_join(payload, root, name);
}

FsResult trash_put(const StorageLocation *source) {
    StorageLocation root, info, payload;
    FsEntry entry;
    Record record;
    uint32_t id;
    if (!source) return FS_INVALID_ARGUMENT;
    FsResult result = original_path(&root, source->kind, source->path);
    if (result != FS_OK) return result;
    result = storage_stat(source, &entry);
    if (result != FS_OK) return result;
    if (entry.attributes & 1) return FS_DENIED;
    record.type = entry.is_directory ? 'D' : 'F';
    storage_parent(&root);
    result = storage_stat(&root, &entry);
    if (result != FS_OK) return result;
    if (entry.attributes & 1) return FS_DENIED;
    result = trash_root(source->kind, &root, true);
    if (result == FS_OK) result = next_id(&root, &id);
    if (result == FS_OK) result = slot(&root, id, &info, &payload);
    if (result != FS_OK) return result;
    result = storage_stat(&payload, &entry);
    if (result != FS_NOT_FOUND) return result == FS_OK ? FS_EXISTS : result;
    memcpy(record.tag, marker, sizeof(marker));
    strcpy(record.payload, strrchr(payload.path, '/') + 1);
    strcpy(record.original, source->path);
    /* Persist the destination before moving the only copy. An interrupted
       rename can leave a record without data, which listing ignores. */
    result = write_new(&info, &record, offsetof(Record, original) + strlen(record.original) + 1);
    if (result != FS_OK) return result;
    result = storage_rename(source, &payload);
    if (result != FS_OK && (result == FS_EXISTS || storage_stat(&payload, &entry) == FS_NOT_FOUND))
        storage_unlink(&info);
    return result;
}

static FsResult lookup(const StorageLocation *info, const StorageLocation *payload,
                       StorageLocation *original, bool *directory, bool removed) {
    Record record;
    FsEntry entry;
    uint32_t size;
    FsResult result = read_record(info, &record, sizeof(record), &size);
    if (result != FS_OK) return result;
    if (size <= offsetof(Record, original) || memcmp(record.tag, marker, sizeof(marker)) ||
        memcmp(record.payload, strrchr(payload->path, '/') + 1, sizeof(record.payload)) ||
        (record.type != 'D' && record.type != 'F')) return FS_NOT_FOUND;
    size -= offsetof(Record, original);
    if (memchr(record.original, 0, size) != record.original + size - 1 ||
        original_path(original, info->kind, record.original) != FS_OK) return FS_NOT_FOUND;
    *directory = record.type == 'D';
    result = storage_stat(payload, &entry);
    if (removed) return result == FS_NOT_FOUND ? FS_OK : (result == FS_OK ? FS_BUSY : result);
    if (result == FS_OK && (entry.is_directory != *directory || strcasecmp(entry.name, record.payload)))
        return FS_NOT_FOUND;
    return result;
}

static int newest(const void *left, const void *right) {
    const TrashItem *a = left, *b = right;
    return (a->id < b->id) - (a->id > b->id);
}

void trash_free(TrashList *list) {
    for (size_t i = 0; i < list->count; ++i) free(list->items[i].original);
    free(list->items);
    list->items = NULL;
    list->count = 0;
}

FsResult trash_list(StorageKind kind, TrashList *list) {
    StorageLocation root, original, info, payload;
    StorageDir *dir;
    FsEntry entry;
    size_t capacity = 0;
    bool end;
    if (!list) return FS_INVALID_ARGUMENT;
    list->items = NULL;
    list->count = 0;
    FsResult result = trash_root(kind, &root, false);
    if (result == FS_NOT_FOUND) return FS_OK;
    if (result != FS_OK) return result;
    result = storage_opendir(&root, &dir);
    if (result != FS_OK) return result;
    while ((result = storage_next(dir, &entry, &end)) == FS_OK && !end) {
        uint32_t id = file_id(entry.name, ".INF");
        bool directory;
        if (!id || entry.is_directory) continue;
        result = slot(&root, id, &info, &payload);
        if (result == FS_OK) result = lookup(&info, &payload, &original, &directory, false);
        if (result == FS_NOT_FOUND) continue;
        if (result != FS_OK) break;
        if (list->count == capacity) {
            if (capacity > SIZE_MAX / sizeof(TrashItem) / 2) { result = FS_NO_MEMORY; break; }
            capacity = capacity ? capacity * 2 : 8;
            TrashItem *items = realloc(list->items, capacity * sizeof(*items));
            if (!items) { result = FS_NO_MEMORY; break; }
            list->items = items;
        }
        TrashItem *item = &list->items[list->count];
        item->original = malloc(strlen(original.path) + 1);
        if (!item->original) { result = FS_NO_MEMORY; break; }
        strcpy(item->original, original.path);
        item->id = id;
        item->is_directory = directory;
        item->revision = storage_revision(kind);
        ++list->count;
    }
    storage_closedir(dir);
    if (result != FS_OK) trash_free(list);
    else if (list->count > 1) qsort(list->items, list->count, sizeof(*list->items), newest);
    return result;
}

static FsResult selected(StorageKind kind, const TrashItem *item, StorageLocation *info,
                         StorageLocation *payload, StorageLocation *original, bool removed) {
    StorageLocation root;
    bool directory;
    if (!item || !item->original || !item->id || !payload) return FS_INVALID_ARGUMENT;
    FsResult result = trash_root(kind, &root, false);
    if (result == FS_OK) result = slot(&root, item->id, info, payload);
    if (result == FS_OK) result = lookup(info, payload, original, &directory, removed);
    if (result != FS_OK) return result;
    if (strcmp(original->path, item->original) || directory != item->is_directory) return FS_NOT_FOUND;
    if (!removed && storage_revision(kind) != item->revision) return FS_BUSY;
    return FS_OK;
}

FsResult trash_payload(StorageKind kind, const TrashItem *item, StorageLocation *out) {
    StorageLocation info, original;
    return selected(kind, item, &info, out, &original, false);
}

FsResult trash_forget(StorageKind kind, const TrashItem *item) {
    StorageLocation info, payload, original;
    FsResult result = selected(kind, item, &info, &payload, &original, true);
    return result == FS_OK ? storage_unlink(&info) : result;
}

FsResult trash_restore(StorageKind kind, const TrashItem *item) {
    StorageLocation info, payload, original;
    FsResult result = selected(kind, item, &info, &payload, &original, false);
    if (result == FS_OK) result = storage_rename(&payload, &original);
    return result == FS_OK ? storage_unlink(&info) : result;
}
