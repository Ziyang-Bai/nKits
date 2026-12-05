#define FILE_FAULTS_IMPLEMENTATION
#include "file_faults.h"
#include "startup.h"
#include "browser.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
    return false; \
} } while (0)

static char root[FILENAME_MAX], error[FILENAME_MAX + 160];

static bool path(char *output, const char *name) {
    CHECK(browser_join_path(output, FILENAME_MAX, root, name));
    return true;
}

static bool put(const char *name, const char *text) {
    char full[FILENAME_MAX], parent[FILENAME_MAX], *slash;
    FILE *file;
    CHECK(path(full, name));
    strcpy(parent, full);
    slash = strrchr(parent, '/');
    *slash = '\0';
    CHECK(files_mkdirs(parent, error, sizeof(error)));
    file = fopen(full, "wb");
    CHECK(file != NULL);
    CHECK(fwrite(text, 1, strlen(text), file) == strlen(text));
    CHECK(fclose(file) == 0);
    return true;
}

static bool content(const char *name, const char *expected) {
    char full[FILENAME_MAX], data[128];
    FILE *file;
    size_t count;
    CHECK(path(full, name));
    file = fopen(full, "rb");
    CHECK(file != NULL);
    count = fread(data, 1, sizeof(data), file);
    CHECK(!ferror(file));
    CHECK(fclose(file) == 0);
    CHECK(count == strlen(expected));
    CHECK(!memcmp(data, expected, count));
    return true;
}

static bool missing(const char *name) {
    char full[FILENAME_MAX];
    struct stat status;
    CHECK(path(full, name));
    CHECK(stat(full, &status) != 0);
    return true;
}

static bool cleanup(void) {
    char full[FILENAME_MAX];
    fault_reset();
    CHECK(path(full, "config"));
    CHECK(files_recover(full, false, error, sizeof(error)));
    return true;
}

static bool test_save_failures(void) {
    char config[FILENAME_MAX], temporary[FILENAME_MAX], backup[FILENAME_MAX];
    FileFault operations[] = {FAULT_WRITE, FAULT_FLUSH, FAULT_CLOSE, FAULT_CORRUPT, FAULT_READ};
    size_t i;
    CHECK(path(config, "config"));
    CHECK(path(temporary, "config.nconfig.tmp"));
    CHECK(path(backup, "config.nconfig.backup"));
    for (i = 0; i < sizeof(operations) / sizeof(operations[0]); i++) {
        CHECK(put("config", "old"));
        fault_add(operations[i], temporary, 0, 1);
        CHECK(!files_save(config, "candidate", 9, error, sizeof(error)));
        CHECK(fault_hits() == 1 && error[0]);
        CHECK(content("config", "old"));
        CHECK(cleanup());
    }
    /* Backup must be verified before the target is opened for writing. */
    CHECK(put("config", "old"));
    fault_add(FAULT_CORRUPT, backup, 0, 1);
    CHECK(!files_save(config, "candidate", 9, error, sizeof(error)));
    CHECK(fault_hits() == 1);
    CHECK(content("config", "old"));
    CHECK(cleanup());
    for (i = 0; i < sizeof(operations) / sizeof(operations[0]); i++) {
        CHECK(put("config", "old"));
        /* Close/read/corruption first occur while creating/verifying backup. */
        fault_add(operations[i], config,
                  operations[i] == FAULT_CLOSE ? 2 :
                  (operations[i] == FAULT_READ || operations[i] == FAULT_CORRUPT ? 2 : 0), 1);
        CHECK(!files_save(config, "candidate", 9, error, sizeof(error)));
        CHECK(fault_hits() == 1);
        CHECK(content("config", "old"));
        CHECK(content("config.nconfig.backup", "old"));
        CHECK(strstr(error, "original restored") != NULL);
        CHECK(cleanup());
    }
    CHECK(put("config", "old"));
    fault_add(FAULT_WRITE, config, 0, 2);
    CHECK(!files_save(config, "candidate", 9, error, sizeof(error)));
    CHECK(fault_hits() == 2);
    CHECK(strstr(error, "backup") != NULL && strstr(error, backup) != NULL);
    CHECK(content("config.nconfig.backup", "old"));
    fault_reset();
    CHECK(files_recover(config, true, error, sizeof(error)));
    CHECK(content("config", "old"));
    CHECK(missing("config.nconfig.backup"));
    CHECK(put("config.nconfig.backup", "old"));
    CHECK(put("config", "current"));
    fault_add(FAULT_WRITE, config, 0, 1);
    CHECK(!files_recover(config, true, error, sizeof(error)));
    CHECK(fault_hits() == 1 && strstr(error, backup) != NULL);
    CHECK(content("config.nconfig.backup", "old"));
    fault_reset();
    CHECK(files_recover(config, true, error, sizeof(error)));
    CHECK(content("config", "old"));
    CHECK(put("config.nconfig.backup", "old"));
    fault_add(FAULT_READ, backup, 0, 1);
    CHECK(!files_recover(config, true, error, sizeof(error)));
    CHECK(fault_hits() == 1);
    CHECK(content("config", "old"));
    CHECK(content("config.nconfig.backup", "old"));
    CHECK(cleanup());
    return true;
}

static bool test_cleanup_and_absence(void) {
    char config[FILENAME_MAX], temporary[FILENAME_MAX], backup[FILENAME_MAX], fresh[FILENAME_MAX];
    char *data;
    size_t size;
    bool exists;
    CHECK(path(config, "config"));
    CHECK(path(temporary, "config.nconfig.tmp"));
    CHECK(path(backup, "config.nconfig.backup"));
    CHECK(path(fresh, "fresh"));
    CHECK(put("config", "old"));
    fault_add(FAULT_REMOVE, temporary, 0, 1);
    CHECK(files_save(config, "new", 3, error, sizeof(error)));
    CHECK(fault_hits() == 1 && strstr(error, temporary) != NULL);
    CHECK(content("config", "new"));
    CHECK(content("config.nconfig.backup", "old"));
    CHECK(cleanup());
    fault_add(FAULT_REMOVE, backup, 0, 1);
    CHECK(files_save(config, "newer", 5, error, sizeof(error)));
    CHECK(fault_hits() == 1 && strstr(error, backup) != NULL);
    CHECK(content("config", "newer"));
    CHECK(content("config.nconfig.backup", "new"));
    CHECK(cleanup());
    fault_add(FAULT_WRITE, fresh, 0, 1);
    CHECK(!files_save(fresh, "new", 3, error, sizeof(error)));
    CHECK(fault_hits() == 1);
    CHECK(missing("fresh"));
    fault_reset();
    CHECK(files_recover(fresh, false, error, sizeof(error)));
    fault_add(FAULT_STAT, config, 0, 1);
    CHECK(!files_exists(config, &exists, error, sizeof(error)));
    CHECK(fault_hits() == 1);
    fault_reset();
    fault_add(FAULT_STAT, fresh, 0, 1);
    CHECK(!files_read(fresh, &data, &size, &exists, error, sizeof(error)));
    CHECK(data == NULL && size == 0 && fault_hits() == 1);
    fault_reset();
    fault_add(FAULT_STAT, backup, 0, 1);
    CHECK(!files_save(config, "bad", 3, error, sizeof(error)));
    CHECK(fault_hits() == 1);
    CHECK(content("config", "newer"));
    CHECK(cleanup());
    CHECK(put("config.nconfig.tmp", "preserve"));
    CHECK(put("unrelated", "keep"));
    CHECK(files_recover(config, false, error, sizeof(error)));
    CHECK(content("unrelated", "keep"));
    return true;
}

static bool test_move_failures(void) {
    char source[FILENAME_MAX], destination[FILENAME_MAX], target[FILENAME_MAX], file[FILENAME_MAX];
    FileList list;
    CHECK(put("source/a", "aaa"));
    CHECK(put("source/b", "bbb"));
    CHECK(path(source, "source"));
    CHECK(path(destination, "destination"));
    CHECK(path(target, "destination/b"));
    fault_add(FAULT_WRITE, target, 0, 1);
    CHECK(files_move(source, destination, error, sizeof(error)) == FILES_FAILED);
    CHECK(fault_hits() == 1);
    CHECK(content("source/a", "aaa"));
    CHECK(content("source/b", "bbb"));
    CHECK(missing("destination"));
    fault_reset();
    fault_add(FAULT_WRITE, target, 0, 1);
    fault_add(FAULT_REMOVE, target, 0, 1);
    CHECK(files_move(source, destination, error, sizeof(error)) == FILES_FAILED);
    CHECK(fault_hits() == 2);
    CHECK(strstr(error, "cleanup incomplete") != NULL);
    CHECK(content("source/a", "aaa"));
    CHECK(content("source/b", "bbb"));
    fault_reset();
    CHECK(files_delete(destination, error, sizeof(error)));
    CHECK(path(file, "source/b"));
    fault_add(FAULT_REMOVE, file, 0, 1);
    CHECK(files_move(source, destination, error, sizeof(error)) == FILES_COPIED);
    CHECK(fault_hits() == 1 && strstr(error, file) != NULL);
    CHECK(content("destination/a", "aaa"));
    CHECK(content("destination/b", "bbb"));
    CHECK(content("source/b", "bbb"));
    CHECK(missing("source/a"));
    fault_reset();
    CHECK(files_delete(source, error, sizeof(error)));
    CHECK(put("delete/a", "a"));
    CHECK(put("delete/b", "b"));
    CHECK(path(source, "delete"));
    CHECK(path(file, "delete/b"));
    fault_add(FAULT_REMOVE, file, 0, 1);
    CHECK(!files_delete(source, error, sizeof(error)));
    CHECK(fault_hits() == 1 && strstr(error, file) != NULL);
    CHECK(missing("delete/a"));
    CHECK(content("delete/b", "b"));
    CHECK(content("destination/a", "aaa"));
    fault_reset();
    fault_add(FAULT_READDIR, "", 3, 1);
    CHECK(!files_list(destination, &list));
    CHECK(fault_hits() == 1 && list.items == NULL && list.count == 0);
    fault_reset();
    fault_add(FAULT_CLOSEDIR, "", 0, 1);
    CHECK(!files_list(destination, &list));
    CHECK(fault_hits() == 1 && list.items == NULL && list.count == 0);
    fault_reset();
    CHECK(path(source, "destination/a"));
    CHECK(path(target, "uncreated"));
    fault_add(FAULT_OPEN, source, 0, 1);
    CHECK(files_move(source, target, error, sizeof(error)) == FILES_FAILED);
    CHECK(fault_hits() == 1);
    CHECK(content("destination/a", "aaa"));
    CHECK(missing("uncreated"));
    fault_reset();
    return true;
}

int main(void) {
    char temporary[] = "/tmp/nconfig-faults-XXXXXX";
    bool ok;
    if (!mkdtemp(temporary)) return 1;
    strcpy(root, temporary);
    ok = test_save_failures() && test_cleanup_and_absence() && test_move_failures();
    fault_reset();
    if (!files_delete(root, error, sizeof(error))) {
        fprintf(stderr, "%s\n", error);
        return 1;
    }
    if (!ok) return 1;
    puts("file fault tests passed");
    return 0;
}
