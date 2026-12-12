#define _POSIX_C_SOURCE 200809L
#include "trash.h"
#include "image_disk.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        exit(1); \
    } \
} while (0)

static StorageLocation location(StorageKind kind, const char *path) {
    StorageLocation value;
    CHECK(storage_location(&value, kind, path) == FS_OK);
    return value;
}

static void create(const StorageLocation *path, const char *data) {
    StorageFile *file;
    uint32_t actual;
    CHECK(storage_open(path, FS_OPEN_WRITE | FS_OPEN_CREATE | FS_OPEN_EXCLUSIVE, &file) == FS_OK);
    CHECK(storage_write(file, data, strlen(data), &actual) == FS_OK && actual == strlen(data));
    CHECK(storage_close(file) == FS_OK);
}

static void contents(const StorageLocation *path, const char *data) {
    StorageFile *file;
    char text[32];
    uint32_t actual;
    CHECK(storage_open(path, FS_OPEN_READ, &file) == FS_OK);
    CHECK(storage_size(file) == strlen(data));
    CHECK(storage_read(file, text, sizeof(text), &actual) == FS_OK && actual == strlen(data));
    CHECK(!memcmp(text, data, actual));
    CHECK(storage_close(file) == FS_OK);
}

static TrashList list_items(StorageKind kind, size_t count) {
    TrashList list;
    CHECK(trash_list(kind, &list) == FS_OK && list.count == count);
    return list;
}

static void test_internal(void) {
    StorageLocation root = location(STORAGE_INTERNAL, "/documents");
    StorageLocation bin = location(STORAGE_INTERNAL, "/documents/" TRASH_NAME);
    StorageLocation tag = location(STORAGE_INTERNAL, "/documents/" TRASH_NAME "/NUSB.ID");
    StorageLocation other = location(STORAGE_INTERNAL, "/documents/" TRASH_NAME "/00000001.DEL");
    StorageLocation source, payload;
    char name[249];
    TrashList list;
    FsEntry entry;
    bool owned;
    memset(name, 'x', sizeof(name) - 1);
    name[sizeof(name) - 1] = 0;
    CHECK(storage_join(&source, &root, name) == FS_OK);
    create(&source, "document");
    CHECK(trash_put(&root) == FS_DENIED);
    list = list_items(STORAGE_INTERNAL, 0);
    trash_free(&list);
    CHECK(storage_stat(&bin, &entry) == FS_NOT_FOUND);
    CHECK(storage_mkdir(&bin) == FS_OK);
    create(&tag, "unrelated");
    CHECK(trash_owned(STORAGE_INTERNAL, &owned) == FS_OK && !owned);
    CHECK(trash_put(&source) == FS_EXISTS);
    contents(&source, "document"); contents(&tag, "unrelated");
    CHECK(storage_unlink(&tag) == FS_OK && storage_unlink(&bin) == FS_OK);

    CHECK(trash_put(&source) == FS_OK);
    CHECK(trash_owned(STORAGE_INTERNAL, &owned) == FS_OK && owned);
    CHECK(trash_put(&bin) == FS_DENIED && trash_put(&tag) == FS_DENIED);
    list = list_items(STORAGE_INTERNAL, 1);
    CHECK(!strcmp(list.items[0].original, source.path));
    CHECK(trash_restore(STORAGE_INTERNAL, &list.items[0]) == FS_OK);
    contents(&source, "document");
    CHECK(trash_put(&source) == FS_OK);
    CHECK(trash_payload(STORAGE_INTERNAL, &list.items[0], &payload) != FS_OK);
    trash_free(&list);
    list = list_items(STORAGE_INTERNAL, 1);
    CHECK(trash_forget(STORAGE_INTERNAL, &list.items[0]) == FS_BUSY);
    CHECK(trash_payload(STORAGE_INTERNAL, &list.items[0], &payload) == FS_OK);
    contents(&payload, "document");
    CHECK(storage_unlink(&payload) == FS_OK);
    CHECK(trash_forget(STORAGE_INTERNAL, &list.items[0]) == FS_OK);
    trash_free(&list);

    create(&other, "foreign");
    create(&source, "new");
    CHECK(trash_put(&source) == FS_OK);
    list = list_items(STORAGE_INTERNAL, 1);
    CHECK(trash_restore(STORAGE_INTERNAL, &list.items[0]) == FS_OK);
    trash_free(&list);
    contents(&source, "new"); contents(&other, "foreign");
    CHECK(storage_unlink(&source) == FS_OK && storage_unlink(&other) == FS_OK);
    CHECK(storage_unlink(&tag) == FS_OK && storage_unlink(&bin) == FS_OK);
}

static void test_bad_record(void) {
    StorageLocation dir = location(STORAGE_INTERNAL, "/documents/xx");
    StorageLocation source = location(STORAGE_INTERNAL, "/documents/xx/data");
    StorageLocation info = location(STORAGE_INTERNAL, "/documents/" TRASH_NAME "/00000001.INF");
    StorageLocation tag = location(STORAGE_INTERNAL, "/documents/" TRASH_NAME "/NUSB.ID");
    StorageLocation payload;
    StorageFile *file;
    uint32_t actual;
    TrashList list;
    CHECK(storage_mkdir(&dir) == FS_OK);
    create(&source, "safe");
    CHECK(trash_put(&source) == FS_OK);
    list = list_items(STORAGE_INTERNAL, 1);
    CHECK(trash_payload(STORAGE_INTERNAL, &list.items[0], &payload) == FS_OK);
    CHECK(storage_open(&info, FS_OPEN_WRITE, &file) == FS_OK);
    CHECK(storage_seek(file, storage_size(file) - sizeof("xx/data")) == FS_OK);
    CHECK(storage_write(file, "..", 2, &actual) == FS_OK && actual == 2);
    CHECK(storage_close(file) == FS_OK);
    CHECK(trash_restore(STORAGE_INTERNAL, &list.items[0]) == FS_NOT_FOUND);
    trash_free(&list);
    list = list_items(STORAGE_INTERNAL, 0);
    trash_free(&list);
    contents(&payload, "safe");
    CHECK(storage_unlink(&payload) == FS_OK && storage_unlink(&info) == FS_OK);
    CHECK(storage_unlink(&tag) == FS_OK && storage_parent(&tag));
    CHECK(storage_unlink(&tag) == FS_OK && storage_unlink(&dir) == FS_OK);
}

static void test_usb(const char *fixtures, const char *image) {
    ImageDisk disk;
    char path[1024], name[766];
    StorageLocation folder = location(STORAGE_USB, "0:/Trash test");
    StorageLocation source, child, payload;
    FsEntry entry;
    TrashList list;
    CHECK(snprintf(path, sizeof(path), "%s/%s", fixtures, image) < (int)sizeof(path));
    CHECK(image_disk_copy(&disk, path, 512));
    CHECK(fs_mount(&disk.device) == FS_OK);
    for (unsigned i = 0; i < 255; ++i) memcpy(name + i * 3, "测", 3);
    name[765] = 0;
    CHECK(storage_mkdir(&folder) == FS_OK);
    CHECK(storage_join(&source, &folder, name) == FS_OK);
    CHECK(storage_join(&child, &folder, "other.txt") == FS_OK);
    create(&child, "inside");
    create(&source, "first");
    CHECK(trash_put(&source) == FS_OK);
    create(&source, "second");
    CHECK(trash_put(&source) == FS_OK && trash_put(&folder) == FS_OK);
    CHECK(storage_stat(&folder, &entry) == FS_NOT_FOUND);
    fs_unmount();
    CHECK(fs_mount(&disk.device) == FS_OK);
    list = list_items(STORAGE_USB, 3);
    CHECK(list.items[0].is_directory && !strcmp(list.items[0].original, folder.path));
    CHECK(trash_restore(STORAGE_USB, &list.items[1]) == FS_NOT_FOUND);
    CHECK(trash_restore(STORAGE_USB, &list.items[0]) == FS_OK);
    trash_free(&list);
    contents(&child, "inside");
    list = list_items(STORAGE_USB, 2);
    CHECK(!list.items[1].is_directory && !strcmp(list.items[1].original, source.path));
    CHECK(trash_restore(STORAGE_USB, &list.items[1]) == FS_OK);
    trash_free(&list);
    list = list_items(STORAGE_USB, 1);
    CHECK(trash_restore(STORAGE_USB, &list.items[0]) == FS_EXISTS);
    CHECK(trash_payload(STORAGE_USB, &list.items[0], &payload) == FS_OK);
    contents(&payload, "second"); contents(&source, "first");
    trash_free(&list);
    CHECK(storage_unlink(&source) == FS_OK);
    list = list_items(STORAGE_USB, 1);
    CHECK(trash_restore(STORAGE_USB, &list.items[0]) == FS_OK);
    trash_free(&list);
    contents(&source, "second");
    disk.fail_write_at = disk.writes + 1;
    CHECK(trash_put(&source) == FS_IO_ERROR);
    fs_unmount();
    disk.fail_write_at = 0;
    CHECK(fs_mount(&disk.device) == FS_OK);
    contents(&source, "second");
    fs_unmount();
    image_disk_close(&disk);
}

int main(int argc, char **argv) {
    char documents[] = "/tmp/nusb-trash-XXXXXX";
    const char *fixtures = argc > 1 ? argv[1] : "build/fixtures";
    CHECK(mkdtemp(documents) != NULL);
    CHECK(setenv("NUSB_TEST_DOCUMENTS", documents, 1) == 0);
    test_internal();
    test_bad_record();
    test_usb(fixtures, "fat32-sfd.img");
    test_usb(fixtures, "exfat-sfd.img");
    CHECK(rmdir(documents) == 0);
    puts("trash tests passed");
    return 0;
}
