#ifndef NUSB_TRASH_H
#define NUSB_TRASH_H

#include "storage.h"
#include <stddef.h>

#define TRASH_NAME "NUSBTRSH"

typedef struct {
    uint32_t id;
    char *original;
    bool is_directory;
    uint64_t revision;
} TrashItem;

typedef struct {
    TrashItem *items;
    size_t count;
} TrashList;

FsResult trash_owned(StorageKind kind, bool *owned);
FsResult trash_put(const StorageLocation *source);
/* Newest first. Refresh the list after changing the volume. */
FsResult trash_list(StorageKind kind, TrashList *list);
void trash_free(TrashList *list);
FsResult trash_restore(StorageKind kind, const TrashItem *item);
/* Run FILE_DELETE on the validated payload before forgetting its record. */
FsResult trash_payload(StorageKind kind, const TrashItem *item, StorageLocation *out);
FsResult trash_forget(StorageKind kind, const TrashItem *item);

#endif
