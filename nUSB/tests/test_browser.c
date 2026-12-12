#include "browser.h"
#include "image_disk.h"
#include "trash.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        exit(1); \
    } \
} while (0)

static void select_name(Browser *browser, const char *name) {
    unsigned i;
    CHECK(browser_load(browser, 0) == FS_OK);
    for (;;) {
        for (i = 0; i < browser->count; ++i) {
            if (!strcmp(browser->entries[i].name, name)) {
                browser->selected = i;
                return;
            }
        }
        CHECK(browser->has_next);
        CHECK(browser_move(browser, 1, true) == FS_OK);
    }
}

static void test_marks(Browser *browser, ImageDisk *disk) {
    BrowserMarks batch;
    unsigned i;
    CHECK(browser_search(browser, "F1") == FS_OK);
    CHECK(browser->count == BROWSER_ROWS && !strcmp(browser->entries[0].name, "f100.txt"));
    CHECK(browser_toggle(browser) == FS_OK && browser_marked(browser, 0));
    CHECK(browser_move(browser, 1, true) == FS_OK && !browser_marked(browser, 0));
    CHECK(browser_toggle(browser) == FS_OK && browser_marked(browser, 0));
    CHECK(browser_load(browser, 0) == FS_OK && browser_marked(browser, 0));
    CHECK(browser_toggle(browser) == FS_OK && !browser_marked(browser, 0));
    CHECK(browser->marks.count == 1 && !strcmp(browser->marks.names[0], "f109.txt"));

    CHECK(browser_select_all(browser, true) == FS_OK && browser->marks.count == 49);
    CHECK(browser_marked(browser, 0));
    CHECK(browser_move(browser, 1, true) == FS_OK && !browser_marked(browser, 0));
    CHECK(browser_marked(browser, 1));
    CHECK(browser_select_all(browser, false) == FS_OK && browser->marks.count == 50);
    CHECK(browser_load(browser, 5) == FS_OK && browser->count == 5 && !browser->has_next);
    for (i = 0; i < browser->count; ++i) CHECK(browser_marked(browser, i));
    CHECK(browser_select_all(browser, true) == FS_OK && browser->marks.count == 0);
    CHECK(browser_toggle(browser) == FS_OK);
    CHECK(browser_search(browser, "no matches") == FS_OK);
    CHECK(!browser->count && !browser->marks.count && browser_toggle(browser) == FS_NOT_FOUND);
    CHECK(browser_search(browser, "AdMe") == FS_OK && browser->count == 1);
    CHECK(!strcmp(browser->entries[0].name, "README.TXT"));
    CHECK(browser_search(browser, "界界") == FS_OK && browser->count == 1);
    CHECK(browser_select_all(browser, false) == FS_OK && browser->marks.count == 1);
    batch = browser->marks;
    browser->marks = (BrowserMarks){0};
    CHECK(browser_search(browser, "资料") == FS_OK && browser->count == 1);
    CHECK(browser_toggle(browser) == FS_OK);
    CHECK(browser_enter(browser) == FS_OK && !browser->filter[0] && !browser->marks.count);
    CHECK(browser->count == 1 && !strcmp(browser->entries[0].name, "inside.txt"));
    CHECK(browser_toggle(browser) == FS_OK);
    CHECK(browser_parent(browser) == FS_OK && !browser->marks.count);
    CHECK(strlen(batch.names[0]) == 757);
    browser_marks_clear(&batch);
    CHECK(browser_toggle(browser) == FS_OK);
    disk->fail_at = disk->reads + 4;
    CHECK(browser_select_all(browser, true) == FS_IO_ERROR);
    CHECK(browser->marks.count == 1 && !strcmp(browser->marks.names[0], "资料"));
    disk->fail_at = 0;
    CHECK(browser_select_all(browser, false) == FS_OK && browser->marks.count == 159);
    browser_storage(browser, STORAGE_USB);
    CHECK(!browser->marks.count);
}

static void test_sort(Browser *browser, ImageDisk *disk) {
    FsTimes times = {0x5d21, 0x5d22, 0x645c, 0x5b83, 0x4a21};
    FsEntry entry;
    uint64_t reads;
    CHECK(browser_search(browser, "f14") == FS_OK);
    CHECK(browser_toggle(browser) == FS_OK);
    CHECK(browser_sort(browser, BROWSER_NAME_DESC) == FS_OK);
    CHECK(!strcmp(browser->entries[0].name, "f149.txt") && !browser_marked(browser, 0));
    reads = disk->reads;
    CHECK(browser_move(browser, 1, true) == FS_OK && browser->count == 1);
    CHECK(browser_marked(browser, 0) && !strcmp(browser->entries[0].name, "f140.txt"));
    CHECK(browser_move(browser, -1, false) == FS_OK && disk->reads == reads);
    CHECK(!strcmp(browser->entries[browser->selected].name, "f141.txt"));
    CHECK(browser_sort(browser, BROWSER_NAME_ASC) == FS_OK && browser_marked(browser, 0));
    CHECK(browser_select_all(browser, true) == FS_OK && browser->marks.count == 9);
    CHECK(!browser_marked(browser, 0) && browser_marked(browser, 1));

    CHECK(fs_utime("0:/f140.txt", &times) == FS_OK);
    times.modified_time = 0x1234;
    CHECK(fs_utime("0:/f141.txt", &times) == FS_OK);
    times.modified_date++;
    CHECK(fs_utime("0:/f142.txt", &times) == FS_OK);
    CHECK(browser_sort(browser, BROWSER_MTIME_DESC) == FS_OK);
    CHECK(!strcmp(browser->entries[0].name, "f142.txt"));
    CHECK(!strcmp(browser->entries[1].name, "f140.txt"));
    CHECK(!strcmp(browser->entries[2].name, "f141.txt"));
    CHECK(fs_stat("0:/f142.txt", &entry) == FS_OK);
    CHECK(browser->entries[0].date == entry.date && browser->entries[0].time == entry.time);
    CHECK(browser->entries[0].identity.entry_offset == entry.identity.entry_offset);
    CHECK(browser_sort(browser, BROWSER_MTIME_ASC) == FS_OK);
    CHECK(!strcmp(browser->entries[BROWSER_ROWS - 1].name, "f140.txt"));
    CHECK(browser_move(browser, 1, true) == FS_OK);
    CHECK(!strcmp(browser->entries[0].name, "f142.txt"));

    CHECK(browser_search(browser, ".txt") == FS_OK);
    CHECK(browser_sort(browser, BROWSER_SIZE_ASC) == FS_OK);
    CHECK(browser->entries[0].size == 1 && !strcmp(browser->entries[0].name, "f000.txt"));
    CHECK(browser->entries[3].size == 3 && strlen(browser->entries[3].name) == 757);
    CHECK(browser_sort(browser, BROWSER_SIZE_DESC) == FS_OK);
    CHECK(browser->entries[0].size == 9000 && !strcmp(browser->entries[0].name, "f149.txt"));
    CHECK(browser_search(browser, "") == FS_OK);
    select_name(browser, "docs");
    CHECK(browser_enter(browser) == FS_OK && !strcmp(browser->path, "0:/docs"));
    CHECK(browser_parent(browser) == FS_OK && browser->page > 0);
    CHECK(!strcmp(browser->entries[browser->selected].name, "docs"));
    CHECK(browser_sort(browser, BROWSER_UNSORTED) == FS_OK);
    CHECK(!strcmp(browser->entries[0].name, "README.TXT"));
}

static void test_trash(Browser *browser) {
    StorageLocation source;
    CHECK(fs_mkdir("0:/" TRASH_NAME) == FS_OK);
    CHECK(browser_search(browser, TRASH_NAME) == FS_OK && browser->count == 1);
    CHECK(browser->entries[0].is_directory);
    CHECK(fs_unlink("0:/" TRASH_NAME) == FS_OK);
    CHECK(storage_location(&source, STORAGE_USB, "0:/Deleted") == FS_OK);
    CHECK(storage_mkdir(&source) == FS_OK);
    CHECK(trash_put(&source) == FS_OK);
    CHECK(browser_load(browser, 0) == FS_OK && !browser->count);
    CHECK(browser_select_all(browser, false) == FS_OK && !browser->marks.count);
    browser->directories_only = true;
    CHECK(browser_sort(browser, BROWSER_NAME_ASC) == FS_OK && !browser->count);
    CHECK(fs_mkdir("0:/docs/" TRASH_NAME) == FS_OK);
    CHECK(browser_search(browser, "docs") == FS_OK && browser->count == 1);
    CHECK(browser_enter(browser) == FS_OK && browser->count == 1);
    CHECK(!strcmp(browser->entries[0].name, TRASH_NAME));
}

int main(void) {
    ImageDisk disk;
    Browser *browser = malloc(sizeof(*browser));
    uint64_t reads;
    unsigned i, total = 0;
    char saved[BROWSER_PATH_MAX];
    bool found_last = false, found_long = false, found_hidden = false, found_system = false;
    CHECK(browser != NULL);
    CHECK(image_disk_open(&disk, "build/fixtures/fat32-sfd.img", 512));
    CHECK(fs_mount(&disk.device) == FS_OK);
    browser_init(browser);
    CHECK(browser_load(browser, 0) == FS_OK);
    CHECK(browser->count == BROWSER_ROWS && browser->has_next);
    CHECK(!strcmp(browser->entries[0].name, "README.TXT"));
    CHECK(browser->entries[0].size == 12);
    {
        FsDir *dir;
        FsFile *file;
        FsEntry entry;
        char buf[16];
        uint32_t count;
        bool end;
        CHECK(fs_opendir("0:/", &dir) == FS_OK);
        CHECK(fs_next(dir, &entry, &end) == FS_OK && !end);
        CHECK(!strcmp(entry.name, "README.TXT"));
        CHECK(fs_open("0:/README.TXT", FS_OPEN_READ, &file) == FS_OK);
        CHECK(fs_read(file, buf, 3, &count) == FS_OK && count == 3);
        CHECK(browser_load(browser, 0) == FS_OK);
        CHECK(fs_next(dir, &entry, &end) == FS_OK && !end && !strcmp(entry.name, "docs"));
        CHECK(fs_read(file, buf, sizeof(buf), &count) == FS_OK && count == 9);
        CHECK(!memcmp(buf, "lo nUSB!\n", 9));
        fs_closedir(dir);
        fs_close(file);
    }
    reads = disk.reads;
    CHECK(browser_move(browser, -1, false) == FS_OK && browser->selected == 0);
    for (i = 0; i < BROWSER_ROWS - 1; ++i) CHECK(browser_move(browser, 1, false) == FS_OK);
    CHECK(browser->selected == BROWSER_ROWS - 1 && disk.reads == reads);
    CHECK(browser_move(browser, 1, false) == FS_OK);
    CHECK(browser->page == 1 && browser->selected == 0 && disk.reads > reads);
    CHECK(browser_move(browser, -1, false) == FS_OK);
    CHECK(browser->page == 0 && browser->selected == BROWSER_ROWS - 1);
    for (;;) {
        for (i = 0; i < browser->count; ++i) {
            const char *name = browser->entries[i].name;
            ++total;
            if (!strcmp(name, "f149.txt")) found_last = true;
            if (strlen(name) == 757) found_long = true;
            if (!strcmp(name, "hidden.txt") || !strcmp(name, "HIDDEN.TXT")) found_hidden = true;
            if (!strcmp(name, "system.txt") || !strcmp(name, "SYSTEM.TXT")) found_system = true;
        }
        if (!browser->has_next) break;
        CHECK(browser_move(browser, 1, true) == FS_OK);
    }
    CHECK(total == 159 && found_last && found_long && found_hidden && found_system);
    CHECK(browser->page == (total - 1) / BROWSER_ROWS);
    CHECK(browser->count == (total - 1) % BROWSER_ROWS + 1);
    reads = disk.reads;
    CHECK(browser_move(browser, 1, true) == FS_OK);
    CHECK(browser->selected + 1 == browser->count && disk.reads == reads);
    CHECK(browser_move(browser, -1, true) == FS_OK);
    CHECK(browser->page == (total - 1) / BROWSER_ROWS - 1 && browser->selected == 0);

    select_name(browser, "docs");
    uint32_t parent_page = browser->page;
    unsigned parent_selected = browser->selected;
    CHECK(browser_enter(browser) == FS_OK);
    CHECK(!strcmp(browser->path, "0:/docs") && browser->count == 1);
    CHECK(!strcmp(browser->entries[0].name, "nested.txt") && browser->entries[0].size == 3);
    CHECK(browser_enter(browser) == FS_OK && !strcmp(browser->path, "0:/docs"));
    CHECK(browser_parent(browser) == FS_OK && browser_is_root(browser));
    CHECK(browser->page == parent_page && browser->selected == parent_selected);
    select_name(browser, "empty");
    parent_page = browser->page;
    parent_selected = browser->selected;
    CHECK(browser_enter(browser) == FS_OK && browser->count == 0);
    CHECK(browser_parent(browser) == FS_OK);
    CHECK(browser->page == parent_page && browser->selected == parent_selected);
    select_name(browser, "资料");
    parent_page = browser->page;
    parent_selected = browser->selected;
    CHECK(browser_enter(browser) == FS_OK && !strcmp(browser->path, "0:/资料"));
    CHECK(!strcmp(browser->entries[0].name, "inside.txt"));
    CHECK(browser_parent(browser) == FS_OK);
    CHECK(browser->page == parent_page && browser->selected == parent_selected);
    select_name(browser, "Long filename example.txt");
    CHECK(browser_enter(browser) == FS_OK && browser_is_root(browser));
    select_name(browser, "deep");
    parent_page = browser->page;
    parent_selected = browser->selected;
    CHECK(browser_enter(browser) == FS_OK);
    CHECK(browser_parent(browser) == FS_OK);
    CHECK(browser->page == parent_page && browser->selected == parent_selected);
    CHECK(browser_enter(browser) == FS_OK);
    for (i = 0; i < 16; ++i) {
        CHECK(browser->count == 1 && browser->entries[0].is_directory);
        CHECK(browser_enter(browser) == FS_OK);
    }
    strcpy(saved, browser->path);
    reads = disk.reads;
    CHECK(browser_enter(browser) == FS_PATH_TOO_LONG);
    CHECK(!strcmp(saved, browser->path) && browser->count == 1 && disk.reads == reads);
    CHECK(browser_parent(browser) == FS_OK);

    browser_storage(browser, STORAGE_USB);
    browser->directories_only = true;
    CHECK(browser_load(browser, 0) == FS_OK);
    CHECK(browser->count > 0);
    for (i = 0; i < browser->count; ++i) CHECK(browser->entries[i].is_directory);
    select_name(browser, "docs");
    {
        StorageLocation selected;
        CHECK(browser_selection(browser, &selected) == FS_OK);
        CHECK(selected.kind == STORAGE_USB && !strcmp(selected.path, "0:/docs"));
    }
    CHECK(browser_enter(browser) == FS_OK && browser->count == 0);
    CHECK(browser_parent(browser) == FS_OK && browser_is_root(browser));
    browser_storage(browser, STORAGE_INTERNAL);
    CHECK(browser->kind == STORAGE_INTERNAL && !strcmp(browser->path, "/documents"));
    CHECK(browser_is_root(browser));
    browser_storage(browser, STORAGE_USB);

    browser->directories_only = false;
    test_marks(browser, &disk);
    fs_unmount();
    image_disk_close(&disk);

    CHECK(image_disk_copy(&disk, "build/fixtures/fat32-sfd.img", 512));
    CHECK(fs_mount(&disk.device) == FS_OK);
    test_sort(browser, &disk);
    test_trash(browser);
    CHECK(browser_toggle(browser) == FS_OK);
    image_disk_detach(&disk);
    CHECK(browser_load(browser, 0) == FS_NO_DEVICE && browser->count == 0);
    CHECK(!browser->marks.count);
    fs_unmount();
    image_disk_close(&disk);
    browser_clear(browser);
    free(browser);
    puts("browser tests passed");
    return 0;
}
