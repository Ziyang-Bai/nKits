#include "settings.h"
#include "common/ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CHECK(value) do { if (!(value)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #value); exit(1); } } while (0)

const char *get_documents_dir(void) { return "/documents"; }

int main(void) {
    char directory[] = "/tmp/nedit-settings-XXXXXX";
    char program[512], config[512], backup[544];
    FILE *file;
    CHECK(mkdtemp(directory));
    CHECK(snprintf(program, sizeof(program), "%s/nedit.tns", directory) > 0);
    CHECK(snprintf(config, sizeof(config), "%s/nedit-settings.tns", directory) > 0);
    CHECK(snprintf(backup, sizeof(backup), "%s.nedit.backup", config) > 0);
    settings_init(program);
    CHECK(!settings_pinyin_first());
    CHECK(settings_set_order(true));
    settings_init(program);
    CHECK(settings_pinyin_first());
    CHECK(settings_set_order(false));
    settings_init(program);
    CHECK(!settings_pinyin_first());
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
    CHECK(rmdir(directory) == 0);
    puts("PASS nEdit settings: persisted input order and failed-save recovery");
    return 0;
}
