#include "settings.h"
#include "common/ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define CHECK(value) do { if (!(value)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #value); exit(1); } } while (0)

static char documents[] = "/tmp/nedit-settings-XXXXXX";
const char *get_documents_dir(void) { return documents; }

int main(void) {
    char directory[512], program[544], legacy[544], config[544], backup[576], nkits[512], ndless[512];
    char contents[80] = {0};
    const char *original = "ime_order=pinyin,english\nvendor=keep\n";
    FILE *file;
    CHECK(mkdtemp(documents));
    CHECK(snprintf(directory, sizeof(directory), "%s/editor", documents) > 0);
    CHECK(mkdir(directory, 0700) == 0);
    CHECK(snprintf(program, sizeof(program), "%s/nedit.tns", directory) > 0);
    CHECK(snprintf(legacy, sizeof(legacy), "%s/nedit-settings.tns", directory) > 0);
    CHECK(snprintf(ndless, sizeof(ndless), "%s/ndless", documents) > 0);
    CHECK(snprintf(nkits, sizeof(nkits), "%s/ndless/nkits", documents) > 0);
    CHECK(snprintf(config, sizeof(config), "%s/nedit-settings.tns", nkits) > 0);
    CHECK(snprintf(backup, sizeof(backup), "%s.nedit.backup", config) > 0);
    settings_init(program);
    CHECK(!settings_pinyin_first());
    CHECK(!strcmp(settings_directory(), directory));
    CHECK(settings_set_order(true));
    settings_init(program);
    CHECK(settings_pinyin_first());
    CHECK(settings_set_order(false));
    settings_init(program);
    CHECK(!settings_pinyin_first());
    CHECK(remove(config) == 0);
    file = fopen(legacy, "wb");
    CHECK(file && fputs(original, file) >= 0 && fclose(file) == 0);
    settings_init(program);
    CHECK(settings_pinyin_first());
    CHECK(!strcmp(settings_directory(), directory));
    CHECK(access(legacy, F_OK) != 0);
    file = fopen(config, "rb");
    CHECK(file);
    CHECK(fread(contents, 1, sizeof(contents) - 1, file) == strlen(original));
    CHECK(fclose(file) == 0 && !strcmp(contents, original));
    file = fopen(legacy, "wb");
    CHECK(file && fputs("ime_order=english,pinyin\n", file) >= 0 && fclose(file) == 0);
    settings_init(program);
    CHECK(settings_pinyin_first());
    CHECK(access(legacy, F_OK) == 0);
    CHECK(settings_set_order(false));
    file = fopen(backup, "wb");
    CHECK(file && fputs("recovery", file) >= 0 && fclose(file) == 0);
    CHECK(!settings_set_order(true));
    CHECK(!settings_pinyin_first());
    settings_init(program);
    CHECK(!settings_pinyin_first());
    file = fopen(backup, "rb");
    CHECK(file);
    char recovery[16] = {0};
    CHECK(fread(recovery, 1, sizeof(recovery) - 1, file) == 8 && fclose(file) == 0);
    CHECK(!strcmp(recovery, "recovery"));
    CHECK(remove(backup) == 0);
    CHECK(remove(config) == 0);
    CHECK(remove(legacy) == 0);
    CHECK(rmdir(nkits) == 0 && rmdir(ndless) == 0);
    CHECK(rmdir(directory) == 0);
    CHECK(rmdir(documents) == 0);
    puts("PASS nEdit settings: shared path, migration, target priority and failed-save recovery");
    return 0;
}
