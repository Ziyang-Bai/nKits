#include "association.h"
#include "ui.h"

#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
    return 1; \
} } while (0)

static struct { char key[32], value[128]; } config[16] = {
    {"ext.png", "nsee"}, {"setting", "original"}
};
static unsigned count = 2;
static const char *input;

void cfg_open(void) {}
void cfg_close(void) {}
char *cfg_get(const char *key) {
    for (unsigned i = 0; i < count; ++i)
        if (!strcmp(config[i].key, key)) return config[i].value;
    return NULL;
}
void cfg_register_fileext(const char *extension, const char *program) {
    char key[15];
    snprintf(key, sizeof(key), "ext.%.10s", extension);
    if (cfg_get(key)) return;
    snprintf(config[count].key, sizeof(config[count].key), "%s", key);
    snprintf(config[count].value, sizeof(config[count].value), "%s", program);
    ++count;
}
const char *ui_text(const char *english, const char *chinese, const char *french) {
    (void)chinese; (void)french;
    return english;
}
void ui_message(const char *title, const char *body) { (void)title; (void)body; }
bool ui_input_text(const char *title, const char *label, const char *initial,
                   char *output, size_t capacity) {
    (void)title; (void)label; (void)initial;
    if (!input) return false;
    snprintf(output, capacity, "%s", input);
    return true;
}

int main(void) {
    association_init("/documents/My Tools/renamed-editor.TNS");
    input = ".txt";
    association_show("txt");
    CHECK(cfg_get("ext.txt") && !strcmp(cfg_get("ext.txt"), "renamed-editor"));
    CHECK(!strcmp(cfg_get("ext.png"), "nsee"));
    CHECK(!strcmp(cfg_get("setting"), "original"));

    association_init("/documents/nKits/nhex-legacy.tns");
    association_show("bin");
    CHECK(!strcmp(cfg_get("ext.txt"), "renamed-editor"));
    input = "bin";
    association_show("bin");
    CHECK(!strcmp(cfg_get("ext.bin"), "nhex-legacy"));
    unsigned saved = count;
    association_show("bin");
    CHECK(count == saved);

    input = "abcdefghij";
    association_show("bin");
    CHECK(!strcmp(cfg_get("ext.abcdefghij"), "nhex-legacy"));
    saved = count;
    static const char *const invalid[] = {
        "", ".", "txt.tns", "tns", "TNS", "abcdefghijk", ".abcdefghijk",
        "bad name", "x=y", "x#y", "x/y", "x\\y", "txt\next.bin"
    };
    for (unsigned i = 0; i < sizeof(invalid) / sizeof(*invalid); ++i) {
        input = invalid[i];
        association_show("bin");
        CHECK(count == saved);
    }
    input = NULL;
    association_show("bin");
    CHECK(count == saved);
    input = "dat";
    association_init("/documents/nKits/editor with spaces.tns");
    association_show("txt");
    CHECK(count == saved);
    association_init(NULL);
    association_show("txt");
    CHECK(count == saved);
    puts("file association tests passed");
    return 0;
}
