#include "app.h"
#include "input.h"
#include "settings.h"
#include "ime.h"
#include "nEdit/pinyin/engine.h"
#include "nEdit/pinyin/loader.h"
#include "common/editor_symbols.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define INPUT_PATH "build/nedit-app.txt"
#define OUTPUT_PATH "build/nedit-app-saved.txt"
#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        exit(1); \
    } \
} while (0)

typedef enum { KEY, HOME, CONFIRM, PROMPT, MESSAGE, IME, ENCODING, SETTINGS, SYMBOL, DRAW, SEND, HISTORY, CHOOSE } StepKind;
typedef struct {
    StepKind kind;
    unsigned value;
    uint32_t character;
    const char *path;
} Step;

static App app;
static const Step *steps;
static size_t step_count, step_index;
static bool module_installed, first_pinyin, typography;
static UiLanguage language;

static const Step *next_step(StepKind kind) {
    const Step *step;
    CHECK(step_index < step_count);
    step = &steps[step_index++];
    CHECK(step->kind == kind);
    return step;
}

static char *copy_path(const char *path) {
    char *copy;
    if (!path) return NULL;
    copy = malloc(strlen(path) + 1);
    CHECK(copy != NULL);
    strcpy(copy, path);
    return copy;
}

bool ui_init(Ui *ui) { ui->initialized = true; return true; }
void ui_destroy(Ui *ui) { ui->initialized = false; }
void ui_draw(Ui *ui, Editor *editor, const char *message, bool caps, unsigned modifiers) {
    (void)ui; (void)message;
    CHECK(app.file_open && editor->buffer == &app.buffer);
    if (step_index < step_count && steps[step_index].kind == DRAW) {
        const Step *step = next_step(DRAW);
        CHECK(modifiers == step->value && caps == (step->character != 0));
    }
}
char *ui_choose_file(Ui *ui, const char *initial, bool *create, bool home) {
    const Step *step = next_step(HOME);
    (void)ui; (void)initial;
    CHECK(home == !app.file_open && !app.quit);
    *create = step->value != 0;
    return copy_path(step->path);
}
int ui_confirm_save(Ui *ui) {
    (void)ui;
    CHECK(app.file_open && text_buffer_modified(&app.buffer));
    return (int)next_step(CONFIRM)->value;
}
char *ui_prompt(const char *title, const char *label, const char *initial) {
    (void)title; (void)label; (void)initial;
    return copy_path(next_step(PROMPT)->path);
}
void ui_message(const char *title, const char *message) {
    const Step *step = next_step(MESSAGE);
    (void)title;
    CHECK(!step->path || (step->value ? !strcmp(message, step->path) : strstr(message, step->path) != NULL));
}
UiLanguage ui_language(void) { return language; }
const char *ui_text(const char *english, const char *chinese, const char *french) {
    return language == UI_CHINESE ? chinese : language == UI_FRENCH ? french : english;
}
InputAction ui_show_menu(Ui *ui) { (void)ui; return INPUT_NONE; }
uint32_t editor_symbol(unsigned page, bool full_width) {
    const Step *step = next_step(SYMBOL);
    CHECK(page == step->value && full_width == app.ui.full_width);
    return step->character;
}
uint32_t ui_choose_symbol(Ui *ui) { return editor_symbol(0, ui->full_width); }
const char *editor_template(unsigned id) {
    const Step *step = next_step(SYMBOL);
    CHECK(id == step->value);
    return step->path;
}
const char *get_documents_dir(void) { return "build"; }
InputEvent input_read(void) {
    const Step *step = next_step(KEY);
    InputEvent event = {(InputAction)step->value, step->character};
    CHECK(app.file_open && !app.quit);
    CHECK(!step->path || !strcmp(app.status, step->path));
    return event;
}

const char *settings_directory(void) { return "build"; }
bool settings_pinyin_first(void) { return first_pinyin; }
void settings_show(void) { next_step(SETTINGS); }
bool settings_choose_encoding(TextEncoding *encoding, bool reopen) {
    const Step *step = next_step(ENCODING);
    CHECK(reopen == (step->character != 0));
    *encoding = (TextEncoding)step->value;
    return step->value != TEXT_ENCODING_AUTO;
}
bool ime_available(const char *directory) { (void)directory; return module_installed; }
bool pinyin_control(const char *directory, PinyinSystemRequest *call) {
    CHECK(!strcmp(directory, settings_directory()));
    if (call->action == PINYIN_SYSTEM_SEND) {
        const Step *step = next_step(SEND);
        CHECK(call->language == language && call->length == strlen(step->path));
        CHECK(!memcmp(call->clipboard, step->path, call->length));
        call->enabled = step->value != 0;
        return call->enabled;
    }
    const Step *step = next_step(HISTORY);
    CHECK(call->history && call->action == step->value && call->index == step->character);
    call->enabled = call->options.clipboard = true;
    call->history->count = step->path ? 1 : 0;
    if (step->path) strcpy(call->history->text[0], step->path);
    if (call->action == PINYIN_SYSTEM_READ) {
        strcpy(call->history->text[1], "OS\n中文");
        call->history->count = 2;
    }
    return true;
}
int ui_clipboard_menu(const char *title, const char *const *items, unsigned count, unsigned selected) {
    const Step *step = next_step(CHOOSE);
    CHECK(title && selected < count && step->value < count);
    CHECK(!strcmp(items[step->value], step->path));
    return step->value;
}
int ime_run(const char *directory, ImeHost *host) {
    const Step *step = next_step(IME);
    ImeView view = {.preedit = ""};
    ((PinyinEditor *)host)->typography = typography;
    (void)directory;
    host->draw(host->context, &view);
    for (uint32_t i = 0; i < step->character; ++i) {
        InputEvent event = host->read(host->context);
        if (event.action == INPUT_SEND || event.action == INPUT_HISTORY || event.action == INPUT_EXIT) {
            CHECK(!host->forward(host->context, event));
            return 0;
        }
        if (event.action != INPUT_CHARACTER || !step->path) CHECK(host->forward(host->context, event));
        host->draw(host->context, &view);
    }
    if (step->path) CHECK(host->commit(host->context, step->path, strlen(step->path)));
    return (int)step->value;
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

static void run(const Step *script, size_t count, const char *initial) {
    steps = script;
    step_count = count;
    step_index = 0;
    CHECK(app_init(&app, initial));
    app_run(&app);
    CHECK(step_index == step_count && app.quit && !app.file_open);
    app_destroy(&app);
}
#define RUN(script, initial) run(script, sizeof(script) / sizeof(script[0]), initial)

int main(void) {
    char open_error[256], chinese_open_error[256], french_open_error[256];
    const Step save[] = {
        {KEY, INPUT_CHARACTER, 0x03c0, NULL}, {KEY, INPUT_SAVE, 0, NULL},
        {KEY, INPUT_SAVE, 0, "Saved"}, {KEY, INPUT_RELOAD, 0, "No changes"},
        {KEY, INPUT_OPEN, 0, "Reloaded"}, {HOME, 0, 0, NULL}, {KEY, INPUT_EXIT, 0, NULL}
    };
    const Step reopen[] = {
        {KEY, INPUT_OPEN, 0, NULL}, {HOME, 0, 0, INPUT_PATH},
        {KEY, INPUT_EXIT, 0, NULL}, {HOME, 0, 0, NULL}
    };
    const Step cancel[] = {
        {KEY, INPUT_CHARACTER, 'A', NULL}, {KEY, INPUT_EXIT, 0, NULL},
        {CONFIRM, 3, 0, NULL}, {KEY, INPUT_CHARACTER, 'B', NULL},
        {KEY, INPUT_SAVE, 0, NULL}, {KEY, INPUT_EXIT, 0, NULL}
    };
    const Step discard[] = {
        {KEY, INPUT_CHARACTER, 'X', NULL}, {KEY, INPUT_EXIT, 0, NULL},
        {CONFIRM, 2, 0, NULL}
    };
    const Step confirm_save[] = {
        {KEY, INPUT_CHARACTER, 0x221a, NULL}, {KEY, INPUT_EXIT, 0, NULL},
        {CONFIRM, 1, 0, NULL}
    };
    const Step save_as[] = {
        {KEY, INPUT_CHARACTER, 'Y', NULL}, {KEY, INPUT_SAVE_AS, 0, NULL},
        {PROMPT, 0, 0, NULL}, {KEY, INPUT_CHARACTER, 'Z', NULL},
        {KEY, INPUT_SAVE_AS, 0, NULL}, {PROMPT, 0, 0, OUTPUT_PATH},
        {HOME, 0, 0, NULL}
    };
    const Step failed_save[] = {
        {KEY, INPUT_CHARACTER, 'X', NULL}, {KEY, INPUT_SAVE, 0, NULL},
        {MESSAGE, 0, 0, NULL}, {KEY, INPUT_EXIT, 0, NULL},
        {CONFIRM, 1, 0, NULL}, {MESSAGE, 0, 0, NULL},
        {KEY, INPUT_EXIT, 0, NULL}, {CONFIRM, 2, 0, NULL}
    };
    const Step failed_open[] = {
        {MESSAGE, 1, 0, open_error}, {HOME, 0, 0, INPUT_PATH},
        {KEY, INPUT_EXIT, 0, NULL}, {HOME, 0, 0, NULL}
    };
    const Step home_retry[] = {
        {HOME, 0, 0, "build/missing-directory/file"}, {MESSAGE, 0, 0, NULL},
        {HOME, 0, 0, INPUT_PATH}, {KEY, INPUT_EXIT, 0, NULL}, {HOME, 0, 0, NULL}
    };
    const Step pinyin[] = {
        {KEY, INPUT_CHARACTER, 'A', NULL}, {KEY, INPUT_IME_NEXT, 0, NULL},
        {IME, 1, 0, "\xe4\xbd\xa0\xe5\xa5\xbd"},
        {KEY, INPUT_CHARACTER, 'B', NULL}, {KEY, INPUT_SAVE, 0, NULL},
        {KEY, INPUT_EXIT, 0, NULL}
    };
    const Step pinyin_start[] = {
        {IME, 1, 0, "\xe4\xb8\xad\xe6\x96\x87"}, {KEY, INPUT_SAVE, 0, NULL},
        {KEY, INPUT_EXIT, 0, NULL}
    };
    const Step pinyin_replace[] = {
        {KEY, INPUT_IME_NEXT, 0, NULL}, {IME, 1, 5, "中文"},
        {KEY, INPUT_SELECT_END, 0, NULL},
        {KEY, INPUT_MODIFIERS, 2, NULL}, {DRAW, 2, 0, NULL},
        {KEY, INPUT_CAPS_LOCK, 1, NULL}, {DRAW, 0, 1, NULL},
        {KEY, INPUT_MODIFIERS, 1, NULL}, {DRAW, 1, 1, NULL},
        {KEY, INPUT_CHARACTER, 'z', NULL}, {DRAW, 0, 1, NULL},
        {KEY, INPUT_SAVE, 0, NULL}, {KEY, INPUT_EXIT, 0, NULL}
    };
    const Step width[] = {
        {KEY, INPUT_WIDTH, 0, NULL}, {KEY, INPUT_CHARACTER, 'A', "Full-width"},
        {KEY, INPUT_CHARACTER, 'z', NULL}, {KEY, INPUT_CHARACTER, ' ', NULL},
        {KEY, INPUT_PAIR, '[', NULL}, {KEY, INPUT_CHARACTER, '3', NULL},
        {KEY, INPUT_RIGHT, 0, NULL}, {KEY, INPUT_CHARACTER, '~', NULL},
        {KEY, INPUT_CHARACTER, 0x03c0, NULL}, {KEY, INPUT_IME_NEXT, 0, NULL},
        {IME, 0, 8, NULL}, {KEY, INPUT_CHARACTER, '1', NULL},
        {KEY, INPUT_SYMBOLS, SYMBOL_PUNCT, NULL}, {SYMBOL, SYMBOL_CHINESE_PUNCT, 0x3002, NULL},
        {KEY, INPUT_WIDTH, 0, NULL}, {KEY, INPUT_CHARACTER, ' ', "Half-width"},
        {KEY, INPUT_SAVE, 0, NULL}, {KEY, INPUT_CHARACTER, '2', "Saved"},
        {KEY, INPUT_SAVE, 0, NULL}, {KEY, INPUT_EXIT, 0, "Saved"}
    };
    const Step send[] = {
        {KEY, INPUT_SEND, 0, NULL}, {MESSAGE, 0, 0, "Select text"},
        {KEY, INPUT_SELECT_RIGHT, 0, NULL}, {KEY, INPUT_COPY, 0, NULL},
        {KEY, INPUT_SELECT_ALL, 0, NULL}, {KEY, INPUT_SEND, 0, NULL},
        {SEND, 0, 0, "A\n中"}, {MESSAGE, 0, 0, "nConfig"},
        {KEY, INPUT_IME_NEXT, 0, NULL}, {IME, 0, 1, NULL},
        {KEY, INPUT_SEND, 0, NULL}, {SEND, 1, 0, "A\n中"},
        {MESSAGE, 0, 0, "Ctrl+Shift+V"}, {IME, 1, 0, NULL},
        {KEY, INPUT_PASTE, 0, NULL}, {KEY, INPUT_SAVE, 0, NULL}, {KEY, INPUT_EXIT, 0, NULL}
    };
    const Step history[] = {
        {KEY, INPUT_SELECT_ALL, 0, NULL}, {KEY, INPUT_IME_NEXT, 0, NULL}, {IME, 0, 1, NULL},
        {KEY, INPUT_HISTORY, 0, NULL}, {HISTORY, PINYIN_SYSTEM_READ, 0, "older"},
        {CHOOSE, 0, 0, "older"}, {CHOOSE, 1, 0, "Delete"}, {HISTORY, PINYIN_SYSTEM_DELETE, 0, "OS\n中文"},
        {CHOOSE, 0, 0, "OS 中文"}, {CHOOSE, 0, 0, "Paste"}, {IME, 1, 0, NULL},
        {KEY, INPUT_HISTORY, 0, NULL}, {HISTORY, PINYIN_SYSTEM_READ, 0, "other"},
        {CHOOSE, 2, 0, "Clear history"}, {CHOOSE, 0, 0, "Cancel"},
        {CHOOSE, 2, 0, "Clear history"}, {CHOOSE, 1, 0, "Clear history"},
        {HISTORY, PINYIN_SYSTEM_CLEAR, 2, NULL},
        {KEY, INPUT_SAVE, 0, NULL}, {KEY, INPUT_EXIT, 0, NULL}
    };
    const Step spacing[] = {
        {KEY, INPUT_IME_NEXT, 0, NULL}, {IME, 1, 0, "汉"},
        {KEY, INPUT_CHARACTER, 'A', NULL}, {KEY, INPUT_SAVE, 0, NULL}, {KEY, INPUT_EXIT, 0, NULL}
    };
    const Step clipboard[] = {
        {HOME, 0, 0, INPUT_PATH},
        {KEY, INPUT_SELECT_ALL, 0, NULL}, {KEY, INPUT_PASTE, 0, NULL},
        {KEY, INPUT_COPY, 0, NULL}, {KEY, INPUT_EXIT, 0, NULL},
        {HOME, 0, 0, OUTPUT_PATH},
        {KEY, INPUT_DOCUMENT_END, 0, NULL}, {KEY, INPUT_SELECT_HOME, 0, NULL},
        {KEY, INPUT_PASTE, 0, NULL}, {KEY, INPUT_SELECT_LEFT, 0, NULL},
        {KEY, INPUT_CUT, 0, NULL}, {KEY, INPUT_CUT, 0, NULL},
        {KEY, INPUT_COPY, 0, NULL}, {KEY, INPUT_DOCUMENT_HOME, 0, NULL},
        {KEY, INPUT_PASTE, 0, NULL}, {KEY, INPUT_PASTE, 0, NULL},
        {KEY, INPUT_SAVE, 0, NULL}, {KEY, INPUT_EXIT, 0, "Saved"}, {HOME, 0, 0, NULL}
    };
    const Step symbols[] = {
        {KEY, INPUT_MODIFIERS, 3, NULL}, {DRAW, 3, 0, NULL},
        {KEY, INPUT_SELECT_RIGHT, 0, NULL}, {DRAW, 0, 0, NULL},
        {KEY, INPUT_SYMBOLS, 0, NULL}, {SYMBOL, 0, 0, NULL},
        {KEY, INPUT_SYMBOLS, SYMBOL_CONSTANTS, NULL}, {SYMBOL, SYMBOL_CONSTANTS, 0x03c0, NULL},
        {KEY, INPUT_SELECT_END, 0, NULL}, {KEY, INPUT_PAIR, '[', NULL},
        {KEY, INPUT_PAIR, '{', NULL}, {KEY, INPUT_SYMBOLS, 0, NULL},
        {SYMBOL, 0, 0x221a, NULL}, {KEY, INPUT_SELECT_LEFT, 0, NULL},
        {KEY, INPUT_TEMPLATE, TEMPLATE_TRIG, NULL}, {SYMBOL, TEMPLATE_TRIG, 0, NULL},
        {KEY, INPUT_TEMPLATE, TEMPLATE_TRIG, NULL}, {SYMBOL, TEMPLATE_TRIG, 0, "sin()"},
        {KEY, INPUT_TEMPLATE, TEMPLATE_TEN, NULL}, {SYMBOL, TEMPLATE_TEN, 0, "10^"},
        {KEY, INPUT_CHARACTER, 'x', NULL}, {KEY, INPUT_SAVE, 0, NULL},
        {KEY, INPUT_EXIT, 0, NULL}
    };
    const Step module_missing[] = {
        {KEY, INPUT_IME_NEXT, 0, NULL}, {KEY, INPUT_CHARACTER, 'C', NULL},
        {KEY, INPUT_SYMBOLS, SYMBOL_PUNCT, NULL}, {SYMBOL, SYMBOL_PUNCT, 0, NULL},
        {KEY, INPUT_SAVE, 0, NULL}, {KEY, INPUT_EXIT, 0, NULL}
    };
    const Step convert[] = {
        {KEY, INPUT_SAVE_ENCODING, 0, NULL}, {ENCODING, TEXT_ENCODING_UTF16LE, 0, NULL},
        {KEY, INPUT_EXIT, 0, NULL}
    };
    const Step chinese[] = {
        {KEY, INPUT_CAPS_LOCK, 1, NULL},
        {KEY, INPUT_GOTO, 0, "大写锁定：开"}, {PROMPT, 0, 0, "999"},
        {MESSAGE, 0, 0, "行号格式错误或超出文件范围"},
        {KEY, INPUT_EXIT, 0, "跳转失败"}
    };
    const Step chinese_save[] = {
        {KEY, INPUT_CHARACTER, 'X', NULL}, {KEY, INPUT_SAVE, 0, NULL},
        {MESSAGE, 1, 0, "备份已存在：" INPUT_PATH ".nedit.backup"},
        {KEY, INPUT_EXIT, 0, "保存失败"}, {CONFIRM, 2, 0, NULL}
    };
    const Step chinese_open[] = {
        {MESSAGE, 1, 0, chinese_open_error}, {HOME, 0, 0, INPUT_PATH},
        {KEY, INPUT_EXIT, 0, ""}, {HOME, 0, 0, NULL}
    };
    const Step invalid_encoding[] = {
        {MESSAGE, 1, 0, "UTF-16LE 编码序列无效，字节位置 0"}, {HOME, 0, 0, NULL}
    };
    const Step unrepresentable[] = {
        {KEY, INPUT_CHARACTER, 0x1f600, NULL}, {KEY, INPUT_SAVE_ENCODING, 0, NULL},
        {ENCODING, TEXT_ENCODING_GBK, 0, NULL},
        {MESSAGE, 1, 0, "U+1F600 无法保存为 GBK"},
        {KEY, INPUT_EXIT, 0, NULL}, {CONFIRM, 2, 0, NULL}
    };
    const Step french[] = {
        {KEY, INPUT_CAPS_LOCK, 1, NULL},
        {KEY, INPUT_GOTO, 0, "VERR. MAJ. OUI"}, {PROMPT, 0, 0, "999"},
        {MESSAGE, 0, 0, "Ligne incorrecte ou hors du fichier"},
        {KEY, INPUT_EXIT, 0, "Déplacement refusé"}
    };
    const Step french_save[] = {
        {KEY, INPUT_CHARACTER, 'X', NULL}, {KEY, INPUT_SAVE, 0, NULL},
        {MESSAGE, 1, 0, "la sauvegarde existe déjà : " INPUT_PATH ".nedit.backup"},
        {KEY, INPUT_EXIT, 0, "Enregistrement impossible"}, {CONFIRM, 2, 0, NULL}
    };
    const Step french_open[] = {
        {MESSAGE, 1, 0, french_open_error}, {HOME, 0, 0, INPUT_PATH},
        {KEY, INPUT_EXIT, 0, ""}, {HOME, 0, 0, NULL}
    };
    const Step french_invalid_encoding[] = {
        {MESSAGE, 1, 0, "séquence UTF-16LE invalide à l’octet 0"}, {HOME, 0, 0, NULL}
    };
    const Step french_unrepresentable[] = {
        {KEY, INPUT_CHARACTER, 0x1f600, NULL}, {KEY, INPUT_SAVE_ENCODING, 0, NULL},
        {ENCODING, TEXT_ENCODING_GBK, 0, NULL},
        {MESSAGE, 1, 0, "U+1F600 ne peut pas être enregistré en GBK"},
        {KEY, INPUT_EXIT, 0, NULL}, {CONFIRM, 2, 0, NULL}
    };
    snprintf(open_error, sizeof(open_error), "cannot open file: %s", strerror(ENOENT));
    snprintf(chinese_open_error, sizeof(chinese_open_error), "无法打开文件：%s", strerror(ENOENT));
    snprintf(french_open_error, sizeof(french_open_error), "impossible d’ouvrir le fichier : %s", strerror(ENOENT));
    remove(OUTPUT_PATH);
    remove(INPUT_PATH ".nedit.backup");
    write_file(INPUT_PATH, "text");
    RUN(save, INPUT_PATH);
    expect_file(INPUT_PATH, "\xcf\x80text");
    RUN(reopen, INPUT_PATH);
    expect_file(INPUT_PATH, "\xcf\x80text");
    write_file(INPUT_PATH, "text");
    RUN(cancel, INPUT_PATH);
    expect_file(INPUT_PATH, "ABtext");
    RUN(discard, INPUT_PATH);
    expect_file(INPUT_PATH, "ABtext");
    RUN(confirm_save, INPUT_PATH);
    expect_file(INPUT_PATH, "\xe2\x88\x9a" "ABtext");
    write_file(INPUT_PATH, "text");
    RUN(save_as, INPUT_PATH);
    expect_file(INPUT_PATH, "text");
    expect_file(OUTPUT_PATH, "YZtext");
    write_file(INPUT_PATH ".nedit.backup", "recovery");
    RUN(failed_save, INPUT_PATH);
    expect_file(INPUT_PATH, "text");
    expect_file(INPUT_PATH ".nedit.backup", "recovery");
    RUN(failed_open, "build/missing-directory/file");
    RUN(home_retry, NULL);
    CHECK(remove(INPUT_PATH ".nedit.backup") == 0);
    write_file(INPUT_PATH, "A\n中");
    write_file(OUTPUT_PATH, "head\nreplace");
    RUN(clipboard, NULL);
    expect_file(INPUT_PATH, "A\n中");
    expect_file(OUTPUT_PATH, "中中head\nA\n");
    write_file(INPUT_PATH, "text");
    RUN(symbols, INPUT_PATH);
    expect_file(INPUT_PATH, "π[{sin(10^x)}]");
    module_installed = true;
    write_file(INPUT_PATH, "");
    RUN(width, INPUT_PATH);
    expect_file(INPUT_PATH, "Ａｚ　［３］～π１。 2");
    write_file(INPUT_PATH, "A\n中");
    RUN(send, INPUT_PATH);
    expect_file(INPUT_PATH, "A");
    RUN(history, INPUT_PATH);
    expect_file(INPUT_PATH, "OS\n中文");
    write_file(INPUT_PATH, "");
    typography = true;
    RUN(spacing, INPUT_PATH);
    typography = false;
    expect_file(INPUT_PATH, "汉 A");
    write_file(INPUT_PATH, "replace\nkeep");
    RUN(pinyin_replace, INPUT_PATH);
    expect_file(INPUT_PATH, "中文\nkeep");
    write_file(INPUT_PATH, "text");
    RUN(pinyin, INPUT_PATH);
    expect_file(INPUT_PATH, "A\xe4\xbd\xa0\xe5\xa5\xbd" "Btext");
    first_pinyin = true;
    write_file(INPUT_PATH, "text");
    RUN(pinyin_start, INPUT_PATH);
    expect_file(INPUT_PATH, "\xe4\xb8\xad\xe6\x96\x87text");
    module_installed = false;
    write_file(INPUT_PATH, "text");
    RUN(module_missing, INPUT_PATH);
    expect_file(INPUT_PATH, "Ctext");
    RUN(convert, INPUT_PATH);
    {
        TextBuffer buffer;
        CHECK(text_buffer_open(&buffer, INPUT_PATH));
        CHECK(text_buffer_encoding(&buffer) == TEXT_ENCODING_UTF16LE);
        CHECK(text_buffer_size(&buffer) == 5);
        for (size_t i = 0; i < 5; ++i) {
            uint8_t value;
            CHECK(text_buffer_get(&buffer, i, &value) && value == (uint8_t)"Ctext"[i]);
        }
        text_buffer_close(&buffer);
    }
    language = UI_CHINESE;
    write_file(INPUT_PATH, "text");
    RUN(chinese, INPUT_PATH);
    write_file(INPUT_PATH ".nedit.backup", "recovery");
    RUN(chinese_save, INPUT_PATH);
    expect_file(INPUT_PATH, "text");
    expect_file(INPUT_PATH ".nedit.backup", "recovery");
    CHECK(remove(INPUT_PATH ".nedit.backup") == 0);
    RUN(chinese_open, "build/missing-directory/file");
    write_file(INPUT_PATH, "\xff\xfe\x41");
    RUN(invalid_encoding, INPUT_PATH);
    write_file(INPUT_PATH, "text");
    RUN(unrepresentable, INPUT_PATH);
    expect_file(INPUT_PATH, "text");
    language = UI_FRENCH;
    write_file(INPUT_PATH, "text");
    RUN(french, INPUT_PATH);
    write_file(INPUT_PATH ".nedit.backup", "recovery");
    RUN(french_save, INPUT_PATH);
    expect_file(INPUT_PATH, "text");
    expect_file(INPUT_PATH ".nedit.backup", "recovery");
    CHECK(remove(INPUT_PATH ".nedit.backup") == 0);
    RUN(french_open, "build/missing-directory/file");
    write_file(INPUT_PATH, "\xff\xfe\x41");
    RUN(french_invalid_encoding, INPUT_PATH);
    write_file(INPUT_PATH, "text");
    RUN(french_unrepresentable, INPUT_PATH);
    expect_file(INPUT_PATH, "text");
    language = UI_ENGLISH;
    remove(INPUT_PATH);
    remove(OUTPUT_PATH);
    puts("PASS nEdit: save/home/exit, cancel/discard, failed save/open recovery");
    return 0;
}
