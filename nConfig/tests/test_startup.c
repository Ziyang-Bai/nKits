#include "startup.h"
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
    Startup startup;
    char full[FILENAME_MAX], self[FILENAME_MAX], documents[FILENAME_MAX];
    CHECK(path(self, "apps/nconfig.tns"));
    CHECK(browser_join_path(documents, sizeof(documents), root, ""));
    CHECK(startup_init(&startup, documents, self));
    CHECK(!strcmp(startup.documents, root));
    CHECK(startup_protected(&startup, root));
    CHECK(startup_protected(&startup, startup.active));
    CHECK(startup_protected(&startup, startup.disabled));
    CHECK(startup_protected(&startup, self));
    CHECK(path(full, "apps"));
    CHECK(startup_protected(&startup, full));
    CHECK(path(full, "ndless"));
    CHECK(startup_protected(&startup, full));
    CHECK(path(full, "ndless/startup/../startup-disabled/a"));
    CHECK(startup_protected(&startup, full));
    CHECK(!files_within("/a/b2", "/a/b"));
    CHECK(files_within("/a/b/c", "/a/b/"));
    CHECK(files_within("/a/b/", "/a/b"));
    CHECK(!files_within("/a/b/../c", "/a/b"));
    CHECK(!files_within("/a//b", "/a"));
    CHECK(!startup_init(&startup, "relative", self));
    CHECK(!startup_init(&startup, root, "../self"));
    memset(full, 'x', sizeof(full) - 1);
    full[sizeof(full) - 1] = '\0';
    full[0] = '/';
    CHECK(!startup_init(&startup, full, self));
    return true;
}

static bool test_operations(void) {
    Startup startup;
    char self[FILENAME_MAX], source[FILENAME_MAX], directory[FILENAME_MAX], item[FILENAME_MAX];
    size_t count;
    CHECK(path(self, "apps/nconfig.tns"));
    CHECK(startup_init(&startup, root, self));
    CHECK(put("incoming/A/tool.tns", "program"));
    CHECK(put("incoming/A/data.bin", "data\r\n"));
    CHECK(put("incoming/邻居.tns", "neighbor"));
    CHECK(path(source, "incoming/A"));
    CHECK(files_count(source, &count, error, sizeof(error)) && count == 2);
    CHECK(startup_add(&startup, source, startup.active) == FILES_OK);
    CHECK(missing("incoming/A"));
    CHECK(content("ndless/startup/A/tool.tns", "program"));
    CHECK(content("ndless/startup/A/data.bin", "data\r\n"));
    CHECK(path(item, "ndless/startup/A"));
    CHECK(startup_toggle(&startup, item) == FILES_OK);
    CHECK(missing("ndless/startup/A"));
    CHECK(content("ndless/startup-disabled/A/tool.tns", "program"));
    CHECK(content("ndless/startup-disabled/A/data.bin", "data\r\n"));
    CHECK(path(item, "ndless/startup-disabled/A"));
    CHECK(startup_toggle(&startup, item) == FILES_OK);
    CHECK(missing("ndless/startup-disabled/A"));
    CHECK(content("ndless/startup/A/data.bin", "data\r\n"));
    CHECK(path(item, "ndless/startup/A"));
    CHECK(startup_out(&startup, item, startup.disabled) == FILES_FAILED);
    CHECK(path(directory, "out"));
    CHECK(startup_out(&startup, item, directory) == FILES_OK);
    CHECK(missing("ndless/startup/A"));
    CHECK(content("out/A/tool.tns", "program"));
    CHECK(content("out/A/data.bin", "data\r\n"));
    CHECK(path(source, "incoming/邻居.tns"));
    CHECK(startup_add(&startup, source, startup.active) == FILES_OK);
    CHECK(path(item, "ndless/startup/邻居.tns"));
    CHECK(startup_delete(&startup, item));
    CHECK(missing("ndless/startup/邻居.tns"));
    CHECK(startup_add(&startup, root, startup.active) == FILES_FAILED);
    CHECK(startup_add(&startup, self, startup.active) == FILES_FAILED);
    CHECK(!startup_delete(&startup, startup.active));
    CHECK(!startup_delete(&startup, startup.disabled));
    CHECK(!startup_delete(&startup, root));
    CHECK(startup_toggle(&startup, directory) == FILES_FAILED);
    CHECK(startup_add(&startup, directory, directory) == FILES_FAILED);
    return true;
}

static bool test_conflicts(void) {
    Startup startup;
    char self[FILENAME_MAX], source[FILENAME_MAX], target[FILENAME_MAX], directory[FILENAME_MAX];
    CHECK(path(self, "apps/nconfig.tns"));
    CHECK(startup_init(&startup, root, self));
    CHECK(put("incoming/conflict", "source"));
    CHECK(put("ndless/startup/conflict", "target"));
    CHECK(path(source, "incoming/conflict"));
    CHECK(startup_add(&startup, source, startup.active) == FILES_FAILED);
    CHECK(content("incoming/conflict", "source"));
    CHECK(content("ndless/startup/conflict", "target"));
    CHECK(path(target, "ndless/startup/conflict"));
    CHECK(files_move(source, target, error, sizeof(error)) == FILES_FAILED);
    CHECK(files_move(source, source, error, sizeof(error)) == FILES_FAILED);
    CHECK(path(source, "absent"));
    CHECK(path(target, "missing-target"));
    CHECK(files_move(source, target, error, sizeof(error)) == FILES_FAILED);
    CHECK(missing("missing-target"));
    CHECK(path(source, "out/A"));
    CHECK(path(target, "out/A/subtree"));
    CHECK(files_move(source, target, error, sizeof(error)) == FILES_FAILED);
    CHECK(content("out/A/data.bin", "data\r\n"));
    CHECK(path(directory, "incoming/empty"));
    CHECK(files_mkdirs(directory, error, sizeof(error)));
    CHECK(startup_add(&startup, directory, startup.active) == FILES_OK);
    CHECK(path(directory, "ndless/startup/empty"));
    CHECK(startup_toggle(&startup, directory) == FILES_OK);
    CHECK(path(directory, "ndless/startup-disabled/empty"));
    CHECK(startup_delete(&startup, directory));
    CHECK(missing("ndless/startup-disabled/empty"));
    CHECK(startup_delete(&startup, target) == false);
    CHECK(put("ndless/startup/Delete/a", "a"));
    CHECK(put("ndless/startup/Delete/nested/b", "b"));
    CHECK(path(directory, "ndless/startup/Delete"));
    CHECK(startup_delete(&startup, directory));
    CHECK(missing("ndless/startup/Delete"));
    CHECK(content("ndless/startup/conflict", "target"));
    return true;
}

static bool test_listing(void) {
    char directory[FILENAME_MAX], name[256], full[FILENAME_MAX];
    FileList list;
    size_t i, count;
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
    CHECK(files_count(directory, &count, error, sizeof(error)) && count == 150);
    CHECK(path(full, "many-moved"));
    CHECK(files_move(directory, full, error, sizeof(error)) == FILES_OK);
    CHECK(files_count(full, &count, error, sizeof(error)) && count == 150);
    CHECK(files_delete(full, error, sizeof(error)));
    CHECK(missing("many-moved"));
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
    char temporary[] = "/tmp/nconfig-startup-XXXXXX";
    bool ok;
    if (!mkdtemp(temporary)) return 1;
    strcpy(root, temporary);
    ok = test_paths() && test_operations() && test_conflicts() && test_listing() && test_save();
    if (!files_delete(root, error, sizeof(error))) {
        fprintf(stderr, "%s\n", error);
        return 1;
    }
    if (!ok) return 1;
    puts("startup tests passed");
    return 0;
}
