#include "browser.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define PATH_CAPACITY 512
#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
    return false; \
} } while (0)

static bool make_file(const char *path) {
    FILE *file = fopen(path, "wb");
    CHECK(file != NULL);
    CHECK(fclose(file) == 0);
    return true;
}

static bool test_join(void) {
    char output[PATH_CAPACITY], directory[PATH_CAPACITY];
    CHECK(browser_join_path(output, 5, "ab", "c"));
    CHECK(!strcmp(output, "ab/c"));
    strcpy(output, "unchanged");
    CHECK(!browser_join_path(output, 4, "ab", "c"));
    CHECK(!strcmp(output, "unchanged"));
    CHECK(browser_join_path(output, 5, "ab/", "c"));
    CHECK(!strcmp(output, "ab/c"));
    CHECK(browser_join_path(output, sizeof(output), "", "name"));
    CHECK(!strcmp(output, "name"));
    CHECK(browser_join_path(output, sizeof(output), "/", "name"));
    CHECK(!strcmp(output, "/name"));
    CHECK(browser_join_path(output, sizeof(output), "ab", ""));
    CHECK(!strcmp(output, "ab/"));
    CHECK(browser_join_path(output, 1, "", ""));
    CHECK(!output[0]);
    strcpy(output, "unchanged");
    CHECK(!browser_join_path(output, 0, "", ""));
    CHECK(!strcmp(output, "unchanged"));
    memset(directory, 'x', sizeof(directory) - 3);
    directory[sizeof(directory) - 3] = '\0';
    CHECK(browser_join_path(output, sizeof(output), directory, "a"));
    CHECK(strlen(output) == sizeof(output) - 1);
    strcpy(output, "unchanged");
    CHECK(!browser_join_path(output, sizeof(output), directory, "ab"));
    CHECK(!strcmp(output, "unchanged"));
    return true;
}

static bool test_parent(void) {
    static const struct { const char *path, *root, *expected; } cases[] = {
        {"/documents", "/documents", "/documents"},
        {"/documents/a", "/documents", "/documents"},
        {"/documents/a/b", "/documents", "/documents/a"},
        {"relative", "/documents", "/documents"},
        {"/x", "/documents", "/documents"},
        {"/outside-long/a", "/documents", "/outside-long"},
        {"/documents2/a", "/documents", "/documents2"},
        {"/documents/", "/documents", "/documents"},
        {"/documents/a", "/documents/", "/documents/"},
        {"/x", "/", "/"},
        {"/", "/", "/"}
    };
    char path[PATH_CAPACITY];
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); ++i) {
        strcpy(path, cases[i].path);
        browser_parent_directory(path, cases[i].root);
        CHECK(!strcmp(path, cases[i].expected));
    }
    return true;
}

static bool test_directory(void) {
    BrowserItem items[BROWSER_MAX_ITEMS];
    char long_name[129], path[PATH_CAPACITY];
    size_t count = 99;
    CHECK(mkdir("root", 0700) == 0);
    CHECK(mkdir("root/a-dir", 0700) == 0);
    CHECK(mkdir("root/Z-dir", 0700) == 0);
    CHECK(make_file("root/z-file"));
    CHECK(make_file("root/A-file"));
    CHECK(make_file("root/.hidden"));
    CHECK(symlink("a-dir", "root/linked-dir") == 0);
    CHECK(symlink("A-file", "root/file-link") == 0);
    CHECK(symlink("absent", "root/broken-link") == 0);
    memset(long_name, 'n', 127);
    long_name[127] = '\0';
    snprintf(path, sizeof(path), "root/%s", long_name);
    CHECK(make_file(path));
    long_name[127] = 'n';
    long_name[128] = '\0';
    snprintf(path, sizeof(path), "root/%s", long_name);
    CHECK(make_file(path));
    CHECK(browser_load_directory("root", items, &count, PATH_CAPACITY));
    CHECK(count == 8);
    {
        const char *expected[] = {
            "Z-dir", "a-dir", "linked-dir", ".hidden", "A-file", "file-link", long_name, "z-file"
        };
        long_name[127] = '\0';
        for (size_t i = 0; i < count; ++i) {
            CHECK(!strcmp(items[i].name, expected[i]));
            CHECK(items[i].is_directory == (i < 3));
        }
    }
    CHECK(browser_find_item(items, count, "a-dir") == 1);
    CHECK(browser_find_item(items, count, "linked-dir") == 2);
    CHECK(browser_find_item(items, count, "missing") == 0);
    CHECK(mkdir("empty", 0700) == 0);
    CHECK(browser_load_directory("empty", items, &count, PATH_CAPACITY));
    CHECK(count == 0);
    CHECK(browser_find_item(items, count, "a-dir") == 0);
    count = 99;
    CHECK(!browser_load_directory("absent", items, &count, PATH_CAPACITY));
    CHECK(count == 0);
    count = 99;
    CHECK(!browser_load_directory("root/A-file", items, &count, PATH_CAPACITY));
    CHECK(count == 0);
    return true;
}

static int compare_names(const void *left, const void *right) {
    return strcmp((const char *)left, (const char *)right);
}

static bool test_limit(void) {
    BrowserItem items[BROWSER_MAX_ITEMS];
    char expected[128][BROWSER_NAME_MAX], path[PATH_CAPACITY], long_name[129];
    size_t count, accepted = 0;
    DIR *stream;
    struct dirent *entry;
    CHECK(mkdir("limit", 0700) == 0);
    memset(long_name, 'n', sizeof(long_name) - 1);
    long_name[sizeof(long_name) - 1] = '\0';
    snprintf(path, sizeof(path), "limit/%s", long_name);
    CHECK(make_file(path));
    CHECK(symlink("absent", "limit/broken-link") == 0);
    for (unsigned i = 0; i < 140; ++i) {
        snprintf(path, sizeof(path), "limit/x%03u", i);
        CHECK(make_file(path));
    }
    stream = opendir("limit");
    CHECK(stream != NULL);
    while (accepted < 128 && (entry = readdir(stream)) != NULL) {
        if (entry->d_name[0] != 'x') continue;
        CHECK(strlen(entry->d_name) < sizeof(expected[accepted]));
        strcpy(expected[accepted++], entry->d_name);
    }
    CHECK(closedir(stream) == 0);
    CHECK(accepted == 128);
    qsort(expected, accepted, sizeof(*expected), compare_names);
    CHECK(browser_load_directory("limit", items, &count, PATH_CAPACITY));
    CHECK(count == 128);
    for (size_t i = 0; i < count; ++i) {
        CHECK(!strcmp(items[i].name, expected[i]));
        CHECK(!items[i].is_directory);
    }
    return true;
}

static bool test_initial(void) {
    char output[PATH_CAPACITY];
    CHECK(browser_initial_directory(output, sizeof(output), NULL, "root"));
    CHECK(!strcmp(output, "root"));
    CHECK(browser_initial_directory(output, sizeof(output), "", "root"));
    CHECK(!strcmp(output, "root"));
    CHECK(browser_initial_directory(output, sizeof(output), "absent", "root"));
    CHECK(!strcmp(output, "root"));
    CHECK(browser_initial_directory(output, sizeof(output), "root/a-dir", "root"));
    CHECK(!strcmp(output, "root/a-dir"));
    CHECK(browser_initial_directory(output, sizeof(output), "root/A-file", "root"));
    CHECK(!strcmp(output, "root"));
    CHECK(browser_initial_directory(output, sizeof(output), "root/file-link", "root"));
    CHECK(!strcmp(output, "root"));
    CHECK(browser_initial_directory(output, sizeof(output), "root/linked-dir", "root"));
    CHECK(!strcmp(output, "root/linked-dir"));
    CHECK(browser_initial_directory(output, sizeof(output), "root/broken-link", "root"));
    CHECK(!strcmp(output, "root"));
    strcpy(output, "unchanged");
    CHECK(!browser_initial_directory(output, sizeof(output), "absent", "also-absent"));
    CHECK(!strcmp(output, "unchanged"));
    CHECK(browser_initial_directory(output, sizeof(output), "root/a-dir", "absent"));
    CHECK(!strcmp(output, "root/a-dir"));
    CHECK(browser_initial_directory(output, sizeof(output), NULL, "root/A-file"));
    CHECK(!strcmp(output, "root/A-file"));
    return true;
}

static bool test_path_limit(void) {
    BrowserItem items[BROWSER_MAX_ITEMS];
    char directory[PATH_CAPACITY] = "deep", path[PATH_CAPACITY + 1];
    char name[128], output[PATH_CAPACITY];
    size_t count, length;
    CHECK(mkdir(directory, 0700) == 0);
    while ((length = strlen(directory)) < 384) {
        size_t part = 384 - length - 1;
        if (part > 100) part = 100;
        directory[length++] = '/';
        memset(directory + length, 'd', part);
        directory[length + part] = '\0';
        CHECK(mkdir(directory, 0700) == 0);
    }
    memset(name, 'n', 126);
    name[126] = '\0';
    snprintf(path, sizeof(path), "%.384s/%.127s", directory, name);
    CHECK(strlen(path) == PATH_CAPACITY - 1);
    CHECK(make_file(path));
    CHECK(browser_initial_directory(output, sizeof(output), path, "root"));
    CHECK(!strcmp(output, directory));
    CHECK(unlink(path) == 0);
    CHECK(mkdir(path, 0700) == 0);
    CHECK(browser_initial_directory(output, sizeof(output), path, "root"));
    CHECK(!strcmp(output, path));
    name[126] = 'n';
    name[127] = '\0';
    snprintf(path, sizeof(path), "%.384s/%.127s", directory, name);
    CHECK(strlen(path) == PATH_CAPACITY);
    CHECK(make_file(path));
    strcpy(output, "unchanged");
    CHECK(!browser_initial_directory(output, sizeof(output), path, "root"));
    CHECK(!strcmp(output, "unchanged"));
    CHECK(browser_load_directory(directory, items, &count, PATH_CAPACITY));
    CHECK(count == 1);
    name[126] = '\0';
    CHECK(!strcmp(items[0].name, name));
    CHECK(items[0].is_directory);
    return true;
}

static void remove_tree(const char *path) {
    struct stat status;
    if (lstat(path, &status)) return;
    if (S_ISDIR(status.st_mode)) {
        DIR *stream = opendir(path);
        struct dirent *entry;
        if (!stream) return;
        while ((entry = readdir(stream)) != NULL) {
            char child[1024];
            if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, "..")) continue;
            snprintf(child, sizeof(child), "%s/%s", path, entry->d_name);
            remove_tree(child);
        }
        closedir(stream);
        rmdir(path);
    } else unlink(path);
}

int main(void) {
    char directory[] = "/tmp/nkits-browser-XXXXXX";
    bool ok;
    if (!mkdtemp(directory) || chdir(directory)) return 1;
    ok = test_join() && test_parent() && test_directory() && test_limit() &&
         test_initial() && test_path_limit();
    if (chdir("/")) return 1;
    remove_tree(directory);
    if (!ok) return 1;
    puts("browser tests passed");
    return 0;
}
