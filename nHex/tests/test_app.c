#include "app.h"
#include "input.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define INPUT_PATH "build/nhex-app.bin"
#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        exit(1); \
    } \
} while (0)

typedef struct {
    InputAction action;
    uint32_t character;
    const char *status;
} Step;

static App app;
static UiLanguage language;
static const Step *steps;
static size_t step_count, step_index;
static const char *expected_title, *expected_message;
static unsigned message_count;
static unsigned home_calls, open_calls;
static int confirm;

bool ui_init(Ui *ui) { ui->initialized = true; return true; }
void ui_destroy(Ui *ui) { ui->initialized = false; }
void ui_draw(Ui *ui, Editor *editor, const char *message) {
    (void)ui; (void)message;
    CHECK(app.file_open && editor->buffer == &app.buffer);
}
void ui_message(const char *title, const char *message) {
    CHECK(expected_title && expected_message);
    CHECK(!strcmp(title, expected_title));
    CHECK(!strcmp(message, expected_message));
    ++message_count;
}
int ui_confirm_save(Ui *ui) {
    (void)ui;
    CHECK(app.file_open && file_buffer_modified(&app.buffer));
    int choice = confirm;
    confirm = 2;
    return choice;
}
char *ui_prompt(const char *title, const char *label, const char *initial) {
    (void)title; (void)label; (void)initial;
    CHECK(false);
    return NULL;
}
char *ui_choose_file(Ui *ui, const char *initial, bool *create, bool home) {
    (void)ui; (void)initial;
    CHECK(home == !app.file_open && !app.quit);
    *create = false;
    if (home) {
        if (++home_calls > 1) return NULL;
    } else if (++open_calls == 1) return NULL;
    return strdup(INPUT_PATH);
}
InputAction ui_show_menu(Ui *ui) { (void)ui; CHECK(false); return INPUT_NONE; }
UiLanguage ui_language(void) { return language; }
const char *ui_text(const char *english, const char *chinese, const char *french) {
    return language == UI_CHINESE ? chinese : language == UI_FRENCH ? french : english;
}
uint32_t editor_symbol(unsigned page, bool full_width) {
    (void)page;
    CHECK(!full_width);
    return '?';
}
const char *get_documents_dir(void) { return "build"; }
InputEvent input_read(void) {
    const Step *step;
    CHECK(step_index < step_count && app.file_open && !app.quit);
    step = &steps[step_index++];
    CHECK(!step->status || !strcmp(app.status, step->status));
    return (InputEvent){step->action, step->character};
}

static void write_file(const char *path, const char *text) {
    FILE *file = fopen(path, "wb");
    CHECK(file != NULL);
    CHECK(fwrite(text, 1, strlen(text), file) == strlen(text));
    CHECK(fclose(file) == 0);
}

static void expect_file(const char *path, const char *text) {
    FILE *file = fopen(path, "rb");
    char data[64];
    size_t length = strlen(text);
    CHECK(file != NULL && length < sizeof(data));
    CHECK(fread(data, 1, sizeof(data), file) == length);
    CHECK(!memcmp(data, text, length));
    CHECK(fclose(file) == 0);
}

int main(void) {
    char open_error[256];
    const Step input[] = {
        {INPUT_CHARACTER, 0x4e41, NULL},
        {INPUT_CHARACTER, 'g', "HEX accepts 0-9 and A-F"},
        {INPUT_CHARACTER, '4', "HEX accepts 0-9 and A-F"},
        {INPUT_CHARACTER, '1', NULL},
        {INPUT_TOGGLE_MODE, 0, NULL},
        {INPUT_UNSUPPORTED, 0, NULL},
        {INPUT_CHARACTER, 0x03c0, "Printable ASCII only"},
        {INPUT_CHARACTER, 0x03b8, "Printable ASCII only"},
        {INPUT_CHARACTER, 0x4e2d, "Printable ASCII only"},
        {INPUT_CHARACTER, 0x7f, "Printable ASCII only"},
        {INPUT_CHARACTER, 0x1f, "Printable ASCII only"},
        {INPUT_CHARACTER, ' ', "Printable ASCII only"},
        {INPUT_CHARACTER, '~', NULL},
        {INPUT_SAVE, 0, NULL}, {INPUT_SYMBOLS, 0, "Saved"},
        {INPUT_EXIT, 0, NULL}, {INPUT_SAVE, 0, NULL},
        {INPUT_RELOAD, 0, "Saved"}, {INPUT_OPEN, 0, "Reloaded"},
        {INPUT_EXIT, 0, NULL}
    };
    const Step internal[] = {
        {INPUT_OPEN, 0, NULL}, {INPUT_CHARACTER, '4', NULL}, {INPUT_CHARACTER, '2', NULL},
        {INPUT_EXIT, 0, NULL}, {INPUT_EXIT, 0, NULL}
    };
    const Step english_save[] = {
        {INPUT_CHARACTER, 'A', NULL}, {INPUT_SAVE, 0, NULL}, {INPUT_EXIT, 0, "Save failed"}
    };
    const Step chinese_save[] = {
        {INPUT_CHARACTER, 'A', NULL}, {INPUT_SAVE, 0, NULL}, {INPUT_EXIT, 0, "保存失败"}
    };
    const Step french_save[] = {
        {INPUT_CHARACTER, 'A', NULL}, {INPUT_SAVE, 0, NULL}, {INPUT_EXIT, 0, "Enregistrement impossible"}
    };
    remove(INPUT_PATH);
    remove(INPUT_PATH ".nhex.backup");
    write_file(INPUT_PATH, "text");
    CHECK(app_init(&app, INPUT_PATH));
    confirm = 3;
    steps = input;
    step_count = sizeof(input) / sizeof(input[0]);
    step_index = 0;
    app_run(&app);
    CHECK(step_index == step_count && app.quit);
    app_destroy(&app);
    expect_file(INPUT_PATH, "A ~?");
    CHECK(!home_calls && open_calls == 1);
    CHECK(app_init(&app, INPUT_PATH));
    confirm = 1;
    steps = internal;
    step_count = sizeof(internal) / sizeof(internal[0]);
    step_index = 0;
    app_run(&app);
    CHECK(step_index == step_count && app.quit && home_calls == 2 && open_calls == 2);
    app_destroy(&app);
    expect_file(INPUT_PATH, "B ~?");
    CHECK(remove(INPUT_PATH) == 0);
    for (language = UI_ENGLISH; language <= UI_FRENCH; ++language) {
        expected_title = ui_text("Open failed", "打开失败", "Ouverture impossible");
        snprintf(open_error, sizeof(open_error), ui_text("cannot open file: %s", "无法打开文件：%s", "impossible d’ouvrir le fichier : %s"),
                 strerror(ENOENT));
        expected_message = open_error;
        message_count = 0;
        CHECK(!app_init(&app, INPUT_PATH));
        CHECK(message_count == 1 && !app.file_open);
        app_destroy(&app);

        write_file(INPUT_PATH, "text");
        write_file(INPUT_PATH ".nhex.backup", "recovery");
        CHECK(app_init(&app, INPUT_PATH));
        expected_title = ui_text("Save failed", "保存失败", "Enregistrement impossible");
        expected_message = ui_text("backup already exists; recover or remove " INPUT_PATH ".nhex.backup",
                                   "备份已存在，请先恢复或删除：" INPUT_PATH ".nhex.backup",
                                   "la sauvegarde existe déjà ; restaurer ou supprimer : " INPUT_PATH ".nhex.backup");
        message_count = 0;
        steps = language == UI_CHINESE ? chinese_save : language == UI_FRENCH ? french_save : english_save;
        step_count = sizeof(english_save) / sizeof(english_save[0]);
        step_index = 0;
        app_run(&app);
        CHECK(step_index == step_count && message_count == 1 && app.quit);
        app_destroy(&app);
        expect_file(INPUT_PATH, "text");
        expect_file(INPUT_PATH ".nhex.backup", "recovery");
        CHECK(remove(INPUT_PATH) == 0);
        CHECK(remove(INPUT_PATH ".nhex.backup") == 0);
    }
    puts("PASS nHex: English/Chinese/French open and backup errors");
    return 0;
}
