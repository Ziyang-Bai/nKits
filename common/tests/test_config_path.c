#include "config_path.h"
#include "browser.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
    exit(1); \
} } while (0)

int __real_mkdir(const char *path, mode_t mode);

/* Ndless preserves errno when mkdir encounters an existing directory. */
int __wrap_mkdir(const char *path, mode_t mode) {
    struct stat status;
    int saved = errno;
    if (!stat(path, &status) && S_ISDIR(status.st_mode)) {
        errno = saved;
        return -1;
    }
    errno = saved;
    return __real_mkdir(path, mode);
}

static void write_file(const char *path, const void *data, size_t size) {
    FILE *file = fopen(path, "wb");
    CHECK(file);
    CHECK(fwrite(data, 1, size, file) == size);
    CHECK(fclose(file) == 0);
}

static void expect_file(const char *path, const void *data, size_t size) {
    char buffer[80];
    FILE *file = fopen(path, "rb");
    CHECK(file && size <= sizeof(buffer));
    CHECK(fread(buffer, 1, sizeof(buffer), file) == size);
    CHECK(!memcmp(buffer, data, size));
    CHECK(!ferror(file) && fclose(file) == 0);
}

static void physical_documents(void) {
    char documents[] = "/documents/";
    char path[128];
    const char *root = config_documents(documents);
    documents[1] = '\0';
    CHECK(!strcmp(root, "/documents"));
    CHECK(!strcmp(config_documents(documents), "/documents"));
    CHECK(!strcmp(config_documents("/documents"), "/documents"));
    CHECK(browser_join_path(path, sizeof(path), root, "ndless/nkits/nconfig.cfg"));
    CHECK(!strcmp(path, "/documents/ndless/nkits/nconfig.cfg"));
    CHECK(browser_join_path(path, sizeof(path), root, "nconfig.cfg"));
    CHECK(!strcmp(path, "/documents/nconfig.cfg"));
}

int main(void) {
    char documents[] = "/tmp/nkits-config-XXXXXX";
    char legacy[512], path[512], expected[512], directory[512], ndless[512];
    const char value[] = "ime_order=pinyin,english\n\0binary";
    const char newer[] = "ime_order=english,pinyin\n";
    physical_documents();
    CHECK(config_documents(documents) == documents);
    CHECK(mkdtemp(documents));
    CHECK(snprintf(legacy, sizeof(legacy), "%s/nedit-settings.tns", documents) < (int)sizeof(legacy));
    CHECK(snprintf(ndless, sizeof(ndless), "%s/ndless", documents) < (int)sizeof(ndless));
    CHECK(snprintf(directory, sizeof(directory), "%s/ndless/nkits", documents) < (int)sizeof(directory));
    CHECK(snprintf(expected, sizeof(expected), "%s/ndless/nkits/nedit-settings.tns", documents) < (int)sizeof(expected));

    CHECK(config_path(path, sizeof(path), documents, "nedit-settings.tns", legacy));
    CHECK(!strcmp(path, expected));
    CHECK(access(path, F_OK) && errno == ENOENT);
    write_file(legacy, value, sizeof(value));
    CHECK(config_path(path, sizeof(path), documents, "nedit-settings.tns", legacy));
    CHECK(access(legacy, F_OK) && errno == ENOENT);
    expect_file(path, value, sizeof(value));

    write_file(path, newer, sizeof(newer));
    write_file(legacy, value, sizeof(value));
    CHECK(config_path(path, sizeof(path), documents, "nedit-settings.tns", legacy));
    expect_file(path, newer, sizeof(newer));
    expect_file(legacy, value, sizeof(value));
    CHECK(unlink(path) == 0);
    CHECK(unlink(legacy) == 0);

    CHECK(mkdir(legacy, 0700) == 0);
    CHECK(!config_path(path, sizeof(path), documents, "nedit-settings.tns", legacy));
    CHECK(!path[0] && errno == EISDIR);
    CHECK(rmdir(legacy) == 0);
    CHECK(rmdir(directory) == 0);
    CHECK(rmdir(ndless) == 0);
    write_file(ndless, value, sizeof(value));
    write_file(legacy, value, sizeof(value));
    CHECK(!config_path(path, sizeof(path), documents, "nedit-settings.tns", legacy));
    CHECK(!path[0]);
    expect_file(legacy, value, sizeof(value));
    CHECK(!config_path(path, 4, documents, "nedit-settings.tns", legacy));
    CHECK(!path[0] && errno == ENAMETOOLONG);
    CHECK(unlink(ndless) == 0);
    CHECK(unlink(legacy) == 0);
    CHECK(rmdir(documents) == 0);
    puts("config path tests passed");
    return 0;
}
