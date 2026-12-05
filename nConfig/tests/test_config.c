#include "config.h"
#include "files.h"

#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        exit(1); \
    } \
} while (0)

static char root[] = "/tmp/nconfig-config-XXXXXX";

static void path_for(char *path, const char *name) {
    CHECK(snprintf(path, FILENAME_MAX, "%s/%s", root, name) < FILENAME_MAX);
}

static void write_bytes(const char *path, const void *data, size_t length) {
    FILE *file = fopen(path, "wb");
    CHECK(file != NULL);
    CHECK(fwrite(data, 1, length, file) == length);
    CHECK(fclose(file) == 0);
}

static void write_text(const char *path, const char *text) {
    write_bytes(path, text, strlen(text));
}

static void expect_disk(const char *path, const void *expected, size_t length) {
    char *data, error[FILENAME_MAX + 160];
    size_t size;
    bool exists;
    CHECK(files_read(path, &data, &size, &exists, error, sizeof(error)));
    CHECK(exists && size == length && !memcmp(data, expected, length));
    free(data);
}

static void expect_text(const Config *cfg, const char *text) {
    CHECK(cfg->length == strlen(text));
    CHECK(!memcmp(cfg->text, text, cfg->length + 1));
}

static void expect_value(const Config *cfg, const char *key, const char *expected) {
    const char *value;
    size_t length;
    CHECK(config_get(cfg, key, &value, &length));
    CHECK(length == strlen(expected) && !memcmp(value, expected, length));
}

static void expect_missing(const Config *cfg, const char *key) {
    const char *value;
    size_t length;
    CHECK(!config_get(cfg, key, &value, &length));
}

static void test_preserve(void) {
    static const char original[] = "# note\r\next.txt=nedit # keep\r\nvendor.flag=1\r\next.txt=nhex\r\n";
    static const char edited[] = "# note\r\next.txt=newedit # keep\r\nvendor.flag=1\r\next.txt=nhex\r\n";
    static const char deleted[] = "# note\r\n# keep\r\nvendor.flag=1\r\n";
    char path[FILENAME_MAX];
    Config cfg;
    path_for(path, "preserve.tns");
    write_text(path, original);
    CHECK(config_load(&cfg, path));
    CHECK(cfg.exists && !cfg.readonly && cfg.count == 3 && cfg.effective_count == 3);
    CHECK(cfg.original == cfg.text);
    CHECK(config_set(&cfg, "ext.txt", "nedit"));
    CHECK(cfg.original == cfg.text);
    CHECK(config_set(&cfg, "ext.txt", "newedit"));
    CHECK(cfg.original != cfg.text && cfg.original_length == strlen(original));
    CHECK(!memcmp(cfg.original, original, sizeof(original)));
    expect_text(&cfg, edited);
    expect_value(&cfg, "ext.txt", "newedit");
    expect_disk(path, original, strlen(original));
    CHECK(config_save(&cfg));
    CHECK(cfg.original == cfg.text && cfg.exists);
    expect_disk(path, edited, strlen(edited));
    CHECK(config_remove(&cfg, "ext.txt"));
    expect_text(&cfg, deleted);
    expect_missing(&cfg, "ext.txt");
    CHECK(config_save(&cfg));
    expect_disk(path, deleted, strlen(deleted));
    CHECK(config_set(&cfg, "added", ""));
    expect_text(&cfg, "# note\r\n# keep\r\nvendor.flag=1\r\nadded=\r\n");
    expect_value(&cfg, "added", "");
    config_free(&cfg);
    config_free(&cfg);
}

static void test_parser(void) {
    static const char original[] =
        "ignored\n=invalid\n   =invalid\n"
        "  key extra = value ignored\n"
        "\ttab\t=\tvalue\t\n"
        "empty=  # comment\n"
        "equals=a=b\nCase=upper\ncase=lower\n"
        "中文=值\n"
        "hidden# not=a\rstill=comment\n"
        "tail=last";
    char path[FILENAME_MAX];
    Config cfg;
    path_for(path, "parser.tns");
    write_text(path, original);
    CHECK(config_load(&cfg, path) && !cfg.readonly);
    CHECK(cfg.count == 8);
    expect_value(&cfg, "key", "value");
    expect_missing(&cfg, "key extra");
    expect_value(&cfg, "\ttab\t", "\tvalue\t");
    expect_value(&cfg, "empty", "");
    expect_value(&cfg, "equals", "a=b");
    expect_value(&cfg, "Case", "upper");
    expect_value(&cfg, "case", "lower");
    expect_value(&cfg, "中文", "值");
    expect_value(&cfg, "tail", "last");
    expect_missing(&cfg, "still");
    CHECK(config_set(&cfg, "key", "new"));
    CHECK(strstr(cfg.text, "  key extra = new ignored\n") != NULL);
    CHECK(config_set(&cfg, "tail", ""));
    CHECK(cfg.text[cfg.length - 1] == '=');
    CHECK(config_set(&cfg, "new", "a=b\t中"));
    CHECK(strstr(cfg.text, "tail=\nnew=a=b\t中\n") != NULL);
    expect_value(&cfg, "new", "a=b\t中");
    CHECK(config_remove(&cfg, "empty"));
    CHECK(strstr(cfg.text, "# comment\n") != NULL);
    CHECK(strstr(cfg.text, "empty=") == NULL);
    CHECK(!config_set(&cfg, "bad key", "x"));
    CHECK(!config_set(&cfg, "key", "bad value"));
    CHECK(!config_set(&cfg, "key", "bad#value"));
    CHECK(!config_set(&cfg, "key", "bad\nvalue"));
    CHECK(config_save(&cfg));
    config_free(&cfg);
    CHECK(config_load(&cfg, path));
    expect_value(&cfg, "new", "a=b\t中");
    config_free(&cfg);
}

static void test_cr(void) {
    char path[FILENAME_MAX];
    Config cfg;
    path_for(path, "cr.tns");
    write_text(path, "a=1\ra=2\rb=3");
    CHECK(config_load(&cfg, path) && !cfg.readonly);
    CHECK(cfg.count == 3 && cfg.effective_count == 1);
    expect_value(&cfg, "a", "1");
    expect_missing(&cfg, "b");
    CHECK(config_remove(&cfg, "a"));
    expect_text(&cfg, "b=3");
    expect_missing(&cfg, "a");
    expect_value(&cfg, "b", "3");
    config_free(&cfg);
    write_text(path, "a=1\rb=2\rc=3\n");
    CHECK(config_load(&cfg, path));
    CHECK(cfg.count == 3 && cfg.effective_count == 2);
    expect_value(&cfg, "b", "2");
    expect_missing(&cfg, "c");
    CHECK(config_set(&cfg, "d", "4"));
    CHECK(cfg.effective_count == 3);
    expect_value(&cfg, "c", "3");
    expect_missing(&cfg, "d");
    config_free(&cfg);
    write_text(path, "a=1 # comment\r");
    CHECK(config_load(&cfg, path));
    CHECK(config_set(&cfg, "b", "2"));
    expect_text(&cfg, "a=1 # comment\r\nb=2\n");
    expect_value(&cfg, "b", "2");
    config_free(&cfg);
    write_text(path, "a=1\rb=2#keep\rinside\nneighbor=x");
    CHECK(config_load(&cfg, path));
    CHECK(config_remove(&cfg, "b"));
    expect_text(&cfg, "a=1\r#keep\rinside\nneighbor=x");
    expect_value(&cfg, "neighbor", "x");
    config_free(&cfg);
}

static void test_empty_and_missing(void) {
    char path[FILENAME_MAX], empty[FILENAME_MAX];
    Config cfg;
    path_for(path, "new/ndless/ndless.cfg.tns");
    CHECK(config_load(&cfg, path));
    CHECK(!cfg.exists && !cfg.readonly && cfg.original == cfg.text && !cfg.count);
    expect_text(&cfg, "");
    CHECK(config_remove(&cfg, "absent") && cfg.original == cfg.text);
    CHECK(config_set(&cfg, "key", ""));
    expect_text(&cfg, "key=\n");
    CHECK(config_save(&cfg));
    expect_disk(path, "key=\n", 5);
    config_free(&cfg);
    path_for(empty, "empty.tns");
    write_text(empty, "");
    CHECK(config_load(&cfg, empty) && cfg.exists && !cfg.readonly && !cfg.count);
    CHECK(config_set(&cfg, "ext.123456789", "program"));
    expect_value(&cfg, "ext.123456789", "program");
    CHECK(config_save(&cfg));
    config_free(&cfg);
}

static void test_validation(void) {
    CHECK(config_key_valid("vendor.flag"));
    CHECK(config_key_valid("\t中文"));
    CHECK(!config_key_valid("") && !config_key_valid("a=b") && !config_key_valid("a b"));
    CHECK(!config_key_valid("a#b") && !config_key_valid("a\rb") && !config_key_valid("a\nb"));
    CHECK(config_value_valid("") && config_value_valid("a=b\t中"));
    CHECK(!config_value_valid("a b") && !config_value_valid("a#b"));
    CHECK(!config_value_valid("a\rb") && !config_value_valid("a\nb"));
    CHECK(config_extension_valid("12345678") && config_extension_valid("中文"));
    CHECK(!config_extension_valid("123456789") && !config_extension_valid("中文字"));
    CHECK(!config_extension_valid("") && !config_extension_valid(".txt"));
    CHECK(!config_extension_valid("a/b") && !config_extension_valid("a\\b"));
    CHECK(!config_extension_valid("a.b") && !config_extension_valid("a=b"));
    CHECK(!config_extension_valid("a b") && !config_extension_valid("a\tb"));
    CHECK(!config_extension_valid("a\vb") && !config_extension_valid("a\fb"));
    CHECK(!config_extension_valid("a#b") && !config_extension_valid("a\nb"));
    CHECK(config_extension_valid("TNS"));
    CHECK(config_program_valid("nEdit") && config_program_valid("中文") && config_program_valid("a=b"));
    CHECK(config_program_valid("nedit.TNS"));
    CHECK(!config_program_valid("") && !config_program_valid("nedit.tns"));
    CHECK(!config_program_valid(".") && !config_program_valid(".."));
    CHECK(!config_program_valid("a/b") && !config_program_valid("a\\b"));
    CHECK(!config_program_valid("a b") && !config_program_valid("a#b"));
}

static void test_boundaries(void) {
    char path[FILENAME_MAX], *data = malloc((size_t)USHRT_MAX + 64);
    Config cfg;
    CHECK(data != NULL);
    path_for(path, "boundary.tns");
    memset(data, ' ', USHRT_MAX - 2);
    memcpy(data + USHRT_MAX - 2, "k=v", 3);
    write_bytes(path, data, (size_t)USHRT_MAX + 1);
    CHECK(config_load(&cfg, path) && !cfg.readonly);
    CHECK(cfg.entries[0].value == USHRT_MAX);
    expect_value(&cfg, "k", "v");
    CHECK(config_set(&cfg, "k", "longer"));
    CHECK(config_save(&cfg));
    CHECK(!config_set(&cfg, "new", "x"));
    CHECK(strstr(cfg.error, "16-bit") != NULL);
    CHECK(!cfg.readonly);
    expect_value(&cfg, "k", "longer");
    expect_missing(&cfg, "new");
    config_free(&cfg);
    memset(data, ' ', USHRT_MAX - 1);
    memcpy(data + USHRT_MAX - 1, "k=v", 3);
    write_bytes(path, data, (size_t)USHRT_MAX + 2);
    CHECK(config_load(&cfg, path) && cfg.readonly);
    CHECK(strstr(cfg.error, "16-bit") != NULL);
    CHECK(cfg.original == cfg.text && cfg.length == (size_t)USHRT_MAX + 2);
    CHECK(!config_set(&cfg, "k", "x") && !config_remove(&cfg, "k") && !config_save(&cfg));
    expect_disk(path, data, (size_t)USHRT_MAX + 2);
    config_free(&cfg);
    memcpy(data, "k=", 2);
    memset(data + 2, 'v', (size_t)USHRT_MAX + 16);
    write_bytes(path, data, (size_t)USHRT_MAX + 18);
    CHECK(config_load(&cfg, path) && !cfg.readonly);
    CHECK(cfg.entries[0].value_length == (size_t)USHRT_MAX + 16);
    CHECK(config_set(&cfg, "k", "short"));
    expect_text(&cfg, "k=short");
    config_free(&cfg);
    write_bytes(path, "a=1\0b=2\n", 8);
    CHECK(config_load(&cfg, path) && cfg.readonly && cfg.length == 8);
    CHECK(strstr(cfg.error, "NUL") != NULL);
    CHECK(!config_remove(&cfg, "a"));
    expect_disk(path, "a=1\0b=2\n", 8);
    config_free(&cfg);
    free(data);
}

static void test_external_writes(void) {
    char path[FILENAME_MAX];
    Config cfg;
    path_for(path, "external.tns");
    write_text(path, "key=old\n");
    CHECK(config_load(&cfg, path));
    CHECK(config_set(&cfg, "key", "candidate"));
    write_text(path, "key=external\n");
    CHECK(!config_save(&cfg));
    CHECK(strstr(cfg.error, "changed on disk") != NULL);
    CHECK(cfg.original != cfg.text);
    CHECK(!strcmp(cfg.original, "key=old\n"));
    expect_value(&cfg, "key", "candidate");
    expect_disk(path, "key=external\n", strlen("key=external\n"));
    config_free(&cfg);
    CHECK(config_load(&cfg, path));
    CHECK(config_set(&cfg, "key", "candidate"));
    CHECK(remove(path) == 0);
    CHECK(!config_save(&cfg));
    CHECK(access(path, F_OK) != 0);
    config_free(&cfg);
    CHECK(config_load(&cfg, path) && !cfg.exists);
    CHECK(config_set(&cfg, "key", "candidate"));
    write_text(path, "");
    CHECK(!config_save(&cfg));
    expect_disk(path, "", 0);
    config_free(&cfg);
    CHECK(config_load(&cfg, path) && cfg.exists);
    CHECK(config_set(&cfg, "key", "candidate"));
    CHECK(remove(path) == 0);
    CHECK(!config_save(&cfg));
    config_free(&cfg);
}

static void test_recovery_and_errors(void) {
    char path[FILENAME_MAX], backup[FILENAME_MAX], tmp[FILENAME_MAX];
    char error[FILENAME_MAX + 160];
    Config cfg;
    path_for(path, "recovery.tns");
    CHECK(snprintf(backup, sizeof(backup), "%s.nconfig.backup", path) < (int)sizeof(backup));
    CHECK(snprintf(tmp, sizeof(tmp), "%s.nconfig.tmp", path) < (int)sizeof(tmp));
    write_text(path, "key=old\n");
    write_text(backup, "key=recovery\n");
    CHECK(config_load(&cfg, path));
    CHECK(config_set(&cfg, "key", "new"));
    CHECK(!config_save(&cfg));
    CHECK(strstr(cfg.error, backup) != NULL);
    CHECK(!strcmp(cfg.original, "key=old\n"));
    expect_disk(path, "key=old\n", 8);
    expect_disk(backup, "key=recovery\n", 13);
    CHECK(files_recover(path, true, error, sizeof(error)));
    expect_disk(path, "key=recovery\n", 13);
    CHECK(!config_save(&cfg));
    config_free(&cfg);
    CHECK(config_load(&cfg, path));
    write_text(tmp, "keep temp");
    CHECK(config_set(&cfg, "key", "new"));
    CHECK(!config_save(&cfg));
    CHECK(strstr(cfg.error, tmp) != NULL);
    expect_disk(tmp, "keep temp", 9);
    expect_disk(path, "key=recovery\n", 13);
    CHECK(files_recover(path, false, error, sizeof(error)));
    CHECK(config_save(&cfg));
    expect_disk(path, "key=new\n", 8);
    config_free(&cfg);
    path_for(path, "blocked");
    write_text(path, "not a directory");
    CHECK(!config_load(&cfg, root));
    config_free(&cfg);
    path_for(path, "blocked/child.tns");
    CHECK(!config_load(&cfg, path));
    config_free(&cfg);
    CHECK(!config_set(&cfg, "key", "value"));
    CHECK(!config_remove(&cfg, "key"));
    CHECK(!config_save(&cfg));
}

static void test_long_path(void) {
    char path[FILENAME_MAX + 1];
    Config cfg;
    memset(path, 'p', FILENAME_MAX);
    path[FILENAME_MAX] = '\0';
    CHECK(!config_load(&cfg, path));
    CHECK(strstr(cfg.error, "path too long") != NULL);
    CHECK(strstr(cfg.error, path) != NULL);
    CHECK(!cfg.text && !cfg.original && !cfg.entries);
    config_free(&cfg);
}

int main(void) {
    char error[FILENAME_MAX + 160];
    CHECK(mkdtemp(root) != NULL);
    test_preserve();
    test_parser();
    test_cr();
    test_empty_and_missing();
    test_validation();
    test_boundaries();
    test_external_writes();
    test_recovery_and_errors();
    test_long_path();
    CHECK(files_delete(root, error, sizeof(error)));
    puts("nConfig config tests passed");
    return 0;
}
