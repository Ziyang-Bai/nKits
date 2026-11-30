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
    uint8_t character;
    const char *status;
} Step;

static App app;
static UiLanguage language;
static const Step *steps;
static size_t step_count, step_index;
static const char *expected_title, *expected_message;
static unsigned message_count;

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
    return 2;
}
char *ui_prompt(const char *title, const char *label, const char *initial) {
    (void)title; (void)label; (void)initial;
    CHECK(false);
    return NULL;
}
char *ui_choose_file(Ui *ui, const char *initial, bool *create) {
    (void)ui; (void)initial; (void)create;
    CHECK(false);
    return NULL;
}
void ui_show_menu(Ui *ui) { (void)ui; CHECK(false); }
UiLanguage ui_language(void) { return language; }
const char *ui_text(const char *english, const char *chinese, const char *french) {
    (void)french;
    return language == UI_CHINESE ? chinese : english;
}
void input_wait(void) {}
void wait_no_key_pressed(void) {}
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
    const Step english_save[] = {
        {INPUT_CHARACTER, 'A', NULL}, {INPUT_SAVE, 0, NULL}, {INPUT_EXIT, 0, "Save failed"}
    };
    const Step chinese_save[] = {
        {INPUT_CHARACTER, 'A', NULL}, {INPUT_SAVE, 0, NULL}, {INPUT_EXIT, 0, "保存失败"}
    };
    remove(INPUT_PATH);
    remove(INPUT_PATH ".nhex.backup");
    for (unsigned chinese = 0; chinese < 2; ++chinese) {
        language = chinese ? UI_CHINESE : UI_ENGLISH;
        expected_title = chinese ? "打开失败" : "Open failed";
        snprintf(open_error, sizeof(open_error), chinese ? "无法打开文件：%s" : "cannot open file: %s",
                 strerror(ENOENT));
        expected_message = open_error;
        message_count = 0;
        CHECK(!app_init(&app, INPUT_PATH));
        CHECK(message_count == 1 && !app.file_open);
        app_destroy(&app);

        write_file(INPUT_PATH, "text");
        write_file(INPUT_PATH ".nhex.backup", "recovery");
        CHECK(app_init(&app, INPUT_PATH));
        expected_title = chinese ? "保存失败" : "Save failed";
        expected_message = chinese ? "备份已存在，请先恢复或删除：" INPUT_PATH ".nhex.backup"
                                   : "backup already exists; recover or remove " INPUT_PATH ".nhex.backup";
        message_count = 0;
        steps = chinese ? chinese_save : english_save;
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
    puts("PASS nHex: English/Chinese open and backup errors");
    return 0;
}
