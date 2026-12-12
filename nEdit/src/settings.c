#include "settings.h"
#include "text_buffer.h"
#include "ime.h"
#include "common/ui.h"
#include "common/browser.h"
#include "common/config_path.h"
#include <libndls.h>
#include <stdio.h>
#include <string.h>

#define L(en, zh, fr) ui_text(en, zh, fr)

static char directory[NEDIT_PATH_MAX];
static char path[NEDIT_PATH_MAX];
static bool pinyin_first;

const char *settings_directory(void) { return directory; }
bool settings_pinyin_first(void) { return pinyin_first; }


void settings_init(const char *program) {
    char legacy[NEDIT_PATH_MAX], line[80];
    const char *slash = program ? strrchr(program, '/') : NULL;
    const char *documents = config_documents(get_documents_dir());
    FILE *file;
    pinyin_first = false;
    path[0] = '\0';
    if (slash && (size_t)(slash - program) < sizeof(directory)) {
        memcpy(directory, program, slash - program);
        directory[slash - program] = '\0';
    } else snprintf(directory, sizeof(directory), "%s", documents);
    if (!browser_join_path(legacy, sizeof(legacy), directory, "nedit-settings.tns") ||
        !config_path(path, sizeof(path), documents, "nedit-settings.tns", legacy) ||
        !(file = fopen(path, "rb"))) return;
    while (fgets(line, sizeof(line), file)) {
        line[strcspn(line, "\r\n")] = '\0';
        if (!strcmp(line, "ime_order=pinyin,english")) pinyin_first = true;
        else if (!strcmp(line, "ime_order=english,pinyin")) pinyin_first = false;
    }
    fclose(file);
}

bool settings_set_order(bool first) {
    const char *text = first ? "ime_order=pinyin,english\n" : "ime_order=english,pinyin\n";
    TextBuffer buffer;
    bool ok;
    if (!path[0]) return false;
    if (!text_buffer_open(&buffer, path) && !text_buffer_create(&buffer, path)) return false;
    ok = text_buffer_delete(&buffer, 0, text_buffer_size(&buffer)) &&
         text_buffer_insert_span(&buffer, 0, (const uint8_t *)text, strlen(text)) &&
         text_buffer_set_encoding(&buffer, TEXT_ENCODING_UTF8) && text_buffer_save(&buffer);
    text_buffer_close(&buffer);
    if (ok) pinyin_first = first;
    return ok;
}

void settings_show(void) {
    const char *const orders[] = {L("English > Pinyin", "英文 > 拼音", "Anglais > Pinyin"), L("Pinyin > English", "拼音 > 英文", "Pinyin > Anglais"), NULL};
    int order = pinyin_first;
    UiField fields[] = {
        {.label = L("Input method order", "输入法顺序", "Ordre des méthodes de saisie"), .type = UI_FIELD_CHOICE, .value = &order,
         .min = 0, .max = 1, .step = 1, .choices = orders},
        {.label = L("Flag: next installed input method", "Flag：切换已安装的输入法", "Flag : méthode installée suivante"), .type = UI_FIELD_LABEL},
        {.label = L("First installed entry starts on open", "打开文件时启用首个已安装项", "Première méthode installée à l’ouverture"), .type = UI_FIELD_LABEL},
        {.label = ime_available(directory) ? L("Pinyin module: installed", "拼音模块：已安装", "Module Pinyin : installé") :
                   L("Pinyin: install nedit-pinyin.tns here", "拼音：同目录安装 nedit-pinyin.tns", "Pinyin : installer nedit-pinyin.tns ici"), .type = UI_FIELD_LABEL}
    };
    if (ui_form(L("nEdit - Settings", "nEdit - 设置", "nEdit - Réglages"), fields, sizeof(fields) / sizeof(fields[0])) &&
        !settings_set_order(order != 0))
        ui_message(L("Settings", "设置", "Réglages"), L("Could not save input method order. Previous settings were kept.", "无法保存输入法顺序，原设置未变。", "Impossible d’enregistrer l’ordre de saisie. Les réglages précédents sont conservés."));
}

bool settings_choose_encoding(TextEncoding *encoding, bool reopen) {
    static const TextEncoding encodings[] = {
        TEXT_ENCODING_UTF8, TEXT_ENCODING_UTF8_BOM, TEXT_ENCODING_UTF16LE,
        TEXT_ENCODING_UTF16BE, TEXT_ENCODING_GBK, TEXT_ENCODING_GB18030
    };
    const char *labels[sizeof(encodings) / sizeof(encodings[0])];
    UiCanvas canvas;
    unsigned selected = 0;
    int choice;
    for (unsigned i = 0; i < sizeof(encodings) / sizeof(encodings[0]); ++i) {
        labels[i] = text_encoding_name(encodings[i]);
        if (*encoding == encodings[i]) selected = i;
    }
    if (!ui_canvas_open(&canvas)) return false;
    choice = ui_menu(&canvas, reopen ? L("Reopen with encoding", "按编码重新打开", "Rouvrir avec un encodage") : L("Save with encoding", "按编码保存", "Enregistrer avec un encodage"),
                     labels, sizeof(labels) / sizeof(labels[0]), selected);
    ui_canvas_close(&canvas);
    if (choice < 0) return false;
    *encoding = encodings[choice];
    return true;
}
