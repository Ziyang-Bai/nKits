#include "files.h"
#include "browser.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
    return false; \
} } while (0)

static char root[FILENAME_MAX];
static char error[FILENAME_MAX + 160];

static bool path(char *output, const char *name) {
    CHECK(browser_join_path(output, FILENAME_MAX, root, name));
    return true;
}

static bool put(const char *name, const char *text) {
    char full[FILENAME_MAX];
    CHECK(path(full, name));
    CHECK(files_save(full, text, strlen(text), error, sizeof(error)));
    CHECK(!error[0]);
    return true;
}

static bool content(const char *name, const char *text) {
    char full[FILENAME_MAX], *data;
    size_t size;
    bool exists;
    CHECK(path(full, name));
    CHECK(files_read(full, &data, &size, &exists, error, sizeof(error)));
    CHECK(exists);
    CHECK(size == strlen(text));
    CHECK(!memcmp(data, text, size));
    free(data);
    return true;
}

static bool missing(const char *name) {
    char full[FILENAME_MAX];
    bool exists;
    CHECK(path(full, name));
    CHECK(files_exists(full, &exists, error, sizeof(error)));
    CHECK(!exists);
    return true;
}

static bool test_paths(void) {
    CHECK(!files_within("/a/b2", "/a/b"));
    CHECK(files_within("/a/b/c", "/a/b/"));
    CHECK(files_within("/a/b/", "/a/b"));
    CHECK(!files_within("/a/b/../c", "/a/b"));
    CHECK(!files_within("/a//b", "/a"));
    return true;
}

static bool test_listing(void) {
    char directory[FILENAME_MAX], name[256], full[FILENAME_MAX];
    FileList list;
    size_t i;
    CHECK(path(directory, "many"));
    CHECK(files_mkdirs(directory, error, sizeof(error)));
    for (i = 0; i < 150; i++) {
        snprintf(name, sizeof(name), "many/item%03u", (unsigned)i);
        CHECK(put(name, "x"));
    }
    CHECK(path(full, "many/item050-dir"));
    CHECK(files_mkdirs(full, error, sizeof(error)));
    CHECK(files_list(directory, &list));
    CHECK(list.count == 151);
    CHECK(!strcmp(list.items[0].name, "item000"));
    CHECK(!strcmp(list.items[50].name, "item050"));
    CHECK(!list.items[50].is_directory);
    CHECK(!strcmp(list.items[51].name, "item050-dir"));
    CHECK(list.items[51].is_directory);
    CHECK(!strcmp(list.items[150].name, "item149"));
    for (i = 1; i < list.count; i++) CHECK(strcmp(list.items[i - 1].name, list.items[i].name) < 0);
    files_free(&list);
    CHECK(list.items == NULL && list.count == 0);
    CHECK(files_delete(directory, error, sizeof(error)));
    CHECK(missing("many"));
    strcpy(name, "long/");
    memset(name + 5, 'x', 180);
    name[185] = '\0';
    CHECK(put(name, "long name"));
    CHECK(path(directory, "long"));
    CHECK(files_list(directory, &list));
    CHECK(list.count == 1 && strlen(list.items[0].name) == 180);
    CHECK(!strcmp(list.items[0].name, name + 5));
    files_free(&list);
    CHECK(path(directory, "not-there"));
    CHECK(!files_list(directory, &list));
    CHECK(list.items == NULL && list.count == 0);
    return true;
}

static bool test_save(void) {
    char full[FILENAME_MAX], helper[FILENAME_MAX], *data;
    size_t size;
    bool exists;
    CHECK(path(full, "save/deep/config"));
    CHECK(files_read(full, &data, &size, &exists, error, sizeof(error)));
    CHECK(!exists && !size && data && !data[0]);
    free(data);
    CHECK(files_save(full, "a\0b", 3, error, sizeof(error)));
    CHECK(files_read(full, &data, &size, &exists, error, sizeof(error)));
    CHECK(exists && size == 3 && !memcmp(data, "a\0b", 3) && !data[3]);
    free(data);
    CHECK(files_save(full, "updated", 7, error, sizeof(error)));
    CHECK(content("save/deep/config", "updated"));
    CHECK(missing("save/deep/config.nconfig.tmp"));
    CHECK(missing("save/deep/config.nconfig.backup"));
    CHECK(put("save/deep/config.nconfig.backup", "old"));
    CHECK(!files_save(full, "new", 3, error, sizeof(error)));
    CHECK(content("save/deep/config", "updated"));
    CHECK(content("save/deep/config.nconfig.backup", "old"));
    CHECK(files_recover(full, true, error, sizeof(error)));
    CHECK(content("save/deep/config", "old"));
    CHECK(missing("save/deep/config.nconfig.backup"));
    CHECK(put("save/deep/config.nconfig.tmp", "candidate"));
    CHECK(!files_save(full, "new", 3, error, sizeof(error)));
    CHECK(content("save/deep/config.nconfig.tmp", "candidate"));
    CHECK(files_recover(full, false, error, sizeof(error)));
    CHECK(content("save/deep/config", "old"));
    CHECK(missing("save/deep/config.nconfig.tmp"));
    CHECK(!files_recover(full, true, error, sizeof(error)));
    CHECK(path(helper, "save/deep/config.nconfig.backup"));
    CHECK(files_mkdirs(helper, error, sizeof(error)));
    CHECK(!files_recover(full, false, error, sizeof(error)));
    CHECK(files_delete(helper, error, sizeof(error)));
    CHECK(!files_read(root, &data, &size, &exists, error, sizeof(error)));
    CHECK(path(helper, "save/deep/config/child"));
    CHECK(!files_exists(helper, &exists, error, sizeof(error)));
    return true;
}

int main(void) {
    char temporary[] = "/tmp/nconfig-files-XXXXXX";
    bool ok;
    if (!mkdtemp(temporary)) return 1;
    strcpy(root, temporary);
    ok = test_paths() && test_listing() && test_save();
    if (!files_delete(root, error, sizeof(error))) {
        fprintf(stderr, "%s\n", error);
        return 1;
    }
    if (!ok) return 1;
    puts("file tests passed");
    return 0;
}
