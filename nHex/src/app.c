#include "app.h"

#include "input.h"
#include "common/editor_keys.h"
#include "common/editor_symbols.h"
#include "../../common/error.h"

#include <libndls.h>
#include <ctype.h>
#include <errno.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define L(en, zh, fr) ui_text(en, zh, fr)

static const char *buffer_error(const FileBuffer *buffer) {
    static const ErrorText messages[] = {
        {"dirty page index is too large", "已修改页面索引过大", "index de page modifiée trop grand"},
        {"out of memory indexing dirty pages", "建立修改页面索引的内存不足", "mémoire insuffisante pour indexer les pages modifiées"},
        {"journal seek failed: ", "定位日志失败：", "positionnement dans le journal impossible : "},
        {"journal position failed: ", "获取日志位置失败：", "lecture de la position du journal impossible : "},
        {"journal flush failed: ", "刷新日志失败：", "vidage du journal impossible : "},
        {"path is too long for journal", "日志路径过长", "chemin trop long pour le journal"},
        {"cannot create journal: ", "无法创建日志：", "création du journal impossible : "},
        {"cannot determine file size: ", "无法获取文件大小：", "impossible de déterminer la taille du fichier : "},
        {"read offset is outside file", "读取偏移超出文件", "décalage de lecture hors du fichier"},
        {"read range is outside file", "读取范围超出文件", "plage de lecture hors du fichier"},
        {"write offset is outside file", "写入偏移超出文件", "décalage d’écriture hors du fichier"},
        {"new size cannot be smaller than current size", "新大小不能小于当前大小", "la nouvelle taille ne peut pas être plus petite"},
        {"backup already exists; recover or remove ", "备份已存在，请先恢复或删除：", "la sauvegarde existe déjà ; restaurer ou supprimer : "},
        {"saved file cannot be reopened: ", "保存后无法重新打开文件：", "réouverture du fichier enregistré impossible : "},
        {"save path is empty or too long", "保存路径为空或过长", "chemin d’enregistrement vide ou trop long"},
        {"temporary file flush failed: ", "刷新临时文件失败：", "vidage du fichier temporaire impossible : "},
        {"temporary file close failed: ", "关闭临时文件失败：", "fermeture du fichier temporaire impossible : "},
        {"read failed", "读取失败", "lecture impossible"},
        {"offset is outside SDK range", "偏移超出 SDK 范围", "décalage hors des limites du SDK"},
        {"seek failed: ", "定位失败：", "positionnement impossible : "},
    };
    static const ErrorText operations[] = {
        {"backup ", "备份：", "sauvegarde : "},
        {"install ", "安装新文件：", "installation du nouveau fichier : "},
        {"restore ", "恢复原文件：", "restauration du fichier original : "},
        {"journal ", "日志：", "journal : "},
        {"source ", "源文件：", "source : "},
        {"temporary file ", "临时文件：", "fichier temporaire : "},
    };
    static char text[3 * NHEX_ERROR_MAX];
    const char *error = file_buffer_error(buffer);
    if (ui_language() == UI_ENGLISH) return error;
    return error_translate(error, messages, sizeof(messages) / sizeof(messages[0]),
                           operations, sizeof(operations) / sizeof(operations[0]), text, sizeof(text));
}

static void set_status(App *app, const char *format, ...) {
    va_list args;
    va_start(args, format);
    vsnprintf(app->status, sizeof(app->status), format, args);
    va_end(args);
}

static bool save_file(App *app) {
    if (!file_buffer_modified(&app->buffer)) {
        set_status(app, L("No changes", "没有更改", "Aucune modification"));
        return true;
    }
    if (!file_buffer_save(&app->buffer)) {
        ui_message(L("Save failed", "保存失败", "Enregistrement impossible"), buffer_error(&app->buffer));
        set_status(app, L("Save failed", "保存失败", "Enregistrement impossible"));
        return false;
    }
    set_status(app, L("Saved", "已保存", "Enregistré"));
    return true;
}

static bool resolve_dirty(App *app) {
    int choice;
    if (!app->file_open || !file_buffer_modified(&app->buffer)) {
        return true;
    }
    choice = ui_confirm_save(&app->ui);
    if (choice == 1) {
        return save_file(app);
    }
    return choice == 2;
}

static bool open_file(App *app, const char *path, bool check_dirty) {
    FileBuffer *candidate;

    if (!path || !path[0]) {
        return false;
    }
    if (check_dirty && !resolve_dirty(app)) {
        return false;
    }
    candidate = (FileBuffer *)malloc(sizeof(*candidate));
    if (!candidate) {
        ui_message(L("Open failed", "打开失败", "Ouverture impossible"), L("Not enough memory for page cache", "页面缓存内存不足", "Mémoire insuffisante pour le cache"));
        return false;
    }
    if (!file_buffer_open(candidate, path)) {
        ui_message(L("Open failed", "打开失败", "Ouverture impossible"), buffer_error(candidate));
        free(candidate);
        return false;
    }
    if (app->file_open) {
        file_buffer_close(&app->buffer);
    }
    app->buffer = *candidate;
    free(candidate);
    app->file_open = true;
    editor_init(&app->editor, &app->buffer);
    set_status(app, L("Opened %.70s", "已打开 %.70s", "Ouvert : %.70s"), path);
    return true;
}

static bool parse_file_size(const char *text, uint64_t *value) {
    const char *cursor = text;
    char *end;
    int base = 10;
    unsigned long long parsed;
    if (!cursor || !value) return false;
    while (isspace((unsigned char)*cursor)) cursor++;
    if (cursor[0] == '0' && (cursor[1] == 'x' || cursor[1] == 'X')) {
        base = 16;
        cursor += 2;
    }
    if (!*cursor) return false;
    errno = 0;
    parsed = strtoull(cursor, &end, base);
    if (errno == ERANGE || end == cursor || parsed > UINT64_MAX) return false;
    while (isspace((unsigned char)*end)) end++;
    if (*end) return false;
    *value = (uint64_t)parsed;
    return true;
}

static bool create_file(App *app, const char *path, bool check_dirty) {
    FileBuffer *candidate;
    char *size_text;
    uint64_t initial_size;
    if (!path || !path[0]) return false;
    if (check_dirty && !resolve_dirty(app)) return false;
    size_text = ui_prompt(L("nHex - New File", "nHex - 新建文件", "nHex - Nouveau fichier"), L("Initial size (decimal or 0x)", "初始大小（十进制或 0x）", "Taille initiale (décimale ou 0x)"), "0");
    if (!size_text) return false;
    if (!parse_file_size(size_text, &initial_size)) {
        free(size_text);
        ui_message(L("Create failed", "创建失败", "Création impossible"), L("Initial size is invalid", "初始大小无效", "Taille initiale invalide"));
        return false;
    }
    free(size_text);
    candidate = (FileBuffer *)malloc(sizeof(*candidate));
    if (!candidate) {
        ui_message(L("Create failed", "创建失败", "Création impossible"), L("Not enough memory for page cache", "页面缓存内存不足", "Mémoire insuffisante pour le cache"));
        return false;
    }
    if (!file_buffer_create(candidate, path)) {
        ui_message(L("Create failed", "创建失败", "Création impossible"), buffer_error(candidate));
        file_buffer_close(candidate);
        free(candidate);
        return false;
    }
    if (initial_size && (!file_buffer_extend(candidate, initial_size) ||
                         !file_buffer_save(candidate))) {
        ui_message(L("Create failed", "创建失败", "Création impossible"), buffer_error(candidate));
        file_buffer_close(candidate);
        remove(path);
        free(candidate);
        return false;
    }
    if (app->file_open) file_buffer_close(&app->buffer);
    app->buffer = *candidate;
    free(candidate);
    app->file_open = true;
    editor_init(&app->editor, &app->buffer);
    set_status(app, L("Created %.69s", "已创建 %.69s", "Créé : %.69s"), path);
    return true;
}

static void prompt_open(App *app) {
    const char *initial = app->file_open ? file_buffer_path(&app->buffer) : get_documents_dir();
    bool create = false;
    char *path = ui_choose_file(&app->ui, initial, &create, false);
    if (path) {
        if (create) create_file(app, path, true);
        else open_file(app, path, true);
        free(path);
    }
}

static void prompt_save_as(App *app) {
    char *path = ui_prompt(L("nHex - Save As", "nHex - 另存为", "nHex - Enregistrer sous"), L("Destination path", "目标路径", "Chemin de destination"), file_buffer_path(&app->buffer));
    if (!path) {
        return;
    }
    if (!file_buffer_save_as(&app->buffer, path)) {
        ui_message(L("Save As failed", "另存失败", "Enregistrement sous impossible"), buffer_error(&app->buffer));
        set_status(app, L("Save As failed", "另存失败", "Enregistrement sous impossible"));
    } else {
        set_status(app, L("Saved as %.65s", "已另存为 %.65s", "Enregistré sous %.65s"), path);
    }
    free(path);
}

static void prompt_new(App *app) {
    char suggested[NHEX_PATH_MAX];
    char *path;
    snprintf(suggested, sizeof(suggested), "%s/new.bin", get_documents_dir());
    path = ui_prompt(L("nHex - New File", "nHex - 新建文件", "nHex - Nouveau fichier"), L("New file path", "新文件路径", "Chemin du nouveau fichier"), suggested);
    if (!path) return;
    create_file(app, path, true);
    free(path);
}

static void prompt_extend(App *app) {
    char initial[32];
    char *text;
    uint64_t new_size;
    uint64_t old_size = file_buffer_size(&app->buffer);
    snprintf(initial, sizeof(initial), "%llu", (unsigned long long)old_size);
    text = ui_prompt(L("nHex - Extend", "nHex - 扩展文件", "nHex - Agrandir"), L("New size (decimal or 0x)", "新大小（十进制或 0x）", "Nouvelle taille (décimale ou 0x)"), initial);
    if (!text) return;
    if (!parse_file_size(text, &new_size) || new_size < old_size) {
        ui_message(L("Extend failed", "扩展失败", "Agrandissement impossible"), L("New size must be at least the current size", "新大小不能小于当前大小", "La nouvelle taille ne peut pas être plus petite"));
        set_status(app, L("Extend rejected", "扩展失败", "Agrandissement refusé"));
    } else if (!file_buffer_extend(&app->buffer, new_size)) {
        ui_message(L("Extend failed", "扩展失败", "Agrandissement impossible"), buffer_error(&app->buffer));
        set_status(app, L("Extend failed", "扩展失败", "Agrandissement impossible"));
    } else {
        if (new_size > old_size) {
            app->editor.cursor_offset = old_size;
            app->editor.high_nibble = true;
            editor_ensure_visible(&app->editor);
        }
        set_status(app, L("Size extended to %llu", "文件已扩展至 %llu 字节", "Taille agrandie à %llu octets"), (unsigned long long)new_size);
    }
    free(text);
}

static void prompt_goto(App *app) {
    char initial[32];
    char *expression;
    snprintf(initial, sizeof(initial), "0x%llX", (unsigned long long)app->editor.cursor_offset);
    expression = ui_prompt(L("nHex - Go To", "nHex - 跳转", "nHex - Aller à"), L("Offset (absolute or +/-relative)", "偏移（绝对值或 +/-相对值）", "Décalage (absolu ou +/-relatif)"), initial);
    if (!expression) {
        return;
    }
    if (!editor_go_to(&app->editor, expression)) {
        ui_message(L("Invalid offset", "偏移无效", "Décalage invalide"), L("Offset is malformed or outside the file", "偏移格式错误或超出文件范围", "Décalage incorrect ou hors du fichier"));
        set_status(app, L("Go To rejected", "跳转失败", "Déplacement refusé"));
    } else {
        set_status(app, L("Moved to 0x%llX", "已跳至 0x%llX", "Déplacé à 0x%llX"), (unsigned long long)app->editor.cursor_offset);
    }
    free(expression);
}

static void reload_file(App *app) {
    char path[NHEX_PATH_MAX];
    if (!resolve_dirty(app)) {
        return;
    }
    strncpy(path, file_buffer_path(&app->buffer), sizeof(path) - 1);
    path[sizeof(path) - 1] = '\0';
    if (open_file(app, path, false)) {
        set_status(app, L("Reloaded", "已重新载入", "Rechargé"));
    }
}

static int hex_nibble(uint32_t character) {
    if (character >= '0' && character <= '9') return character - '0';
    if (character >= 'a' && character <= 'f') return character - 'a' + 10;
    if (character >= 'A' && character <= 'F') return character - 'A' + 10;
    return -1;
}

static void input_hint(App *app) {
    set_status(app, "%s", app->editor.mode == EDIT_MODE_HEX ?
               L("HEX accepts 0-9 and A-F", "十六进制仅接受 0-9、A-F", "HEX accepte 0-9 et A-F") :
               L("Printable ASCII only", "仅限可打印的 ASCII 字符", "ASCII imprimable uniquement"));
}

static void handle_character(App *app, uint32_t character) {
    bool ok;
    if (app->editor.mode == EDIT_MODE_HEX) {
        int nibble = hex_nibble(character);
        if (nibble < 0) {
            input_hint(app);
            return;
        }
        ok = editor_input_hex(&app->editor, nibble);
    } else {
        if (character < 0x20 || character > 0x7e) {
            input_hint(app);
            return;
        }
        ok = editor_input_ascii(&app->editor, (uint8_t)character);
    }
    if (!ok) {
        set_status(app, "%s", buffer_error(&app->buffer));
    } else {
        app->status[0] = '\0';
    }
}

static void request_exit(App *app) {
    if (resolve_dirty(app)) {
        app->quit = true;
    }
}

static void handle_event(App *app, InputEvent event) {
    app->ui.modifiers = 0;
    switch (event.action) {
        case INPUT_MODIFIERS: app->ui.modifiers = event.character; break;
        case INPUT_CAPS_LOCK: app->ui.caps_lock = event.character != 0; break;
        case INPUT_UNSUPPORTED: input_hint(app); break;
        case INPUT_SYMBOLS:
            if (app->editor.mode == EDIT_MODE_HEX) input_hint(app);
            else {
                uint32_t value = editor_symbol(event.character);
                if (value) handle_character(app, value);
            }
            break;
        case INPUT_LEFT: editor_move(&app->editor, EDIT_MOVE_LEFT); break;
        case INPUT_RIGHT: editor_move(&app->editor, EDIT_MOVE_RIGHT); break;
        case INPUT_UP: editor_move(&app->editor, EDIT_MOVE_UP); break;
        case INPUT_DOWN: editor_move(&app->editor, EDIT_MOVE_DOWN); break;
        case INPUT_PAGE_UP: editor_move(&app->editor, EDIT_MOVE_PAGE_UP); break;
        case INPUT_PAGE_DOWN: editor_move(&app->editor, EDIT_MOVE_PAGE_DOWN); break;
        case INPUT_HOME: editor_move(&app->editor, EDIT_MOVE_HOME); break;
        case INPUT_END: editor_move(&app->editor, EDIT_MOVE_END); break;
        case INPUT_TOGGLE_MODE:
            editor_toggle_mode(&app->editor);
            set_status(app, L("%s mode", "%s 模式", "Mode %s"), app->editor.mode == EDIT_MODE_HEX ? "HEX" : "ASCII");
            break;
        case INPUT_GOTO: prompt_goto(app); break;
        case INPUT_NEW: prompt_new(app); break;
        case INPUT_EXTEND: prompt_extend(app); break;
        case INPUT_OPEN: prompt_open(app); break;
        case INPUT_SAVE: save_file(app); break;
        case INPUT_SAVE_AS: prompt_save_as(app); break;
        case INPUT_RELOAD: reload_file(app); break;
        case INPUT_MENU: ui_show_menu(&app->ui); break;
        case INPUT_EXIT: request_exit(app); break;
        case INPUT_CHARACTER: handle_character(app, event.character); break;
        case INPUT_NONE: break;
    }
}

bool app_init(App *app, const char *initial_path) {
    bool create = false;
    char *path = NULL;
    memset(app, 0, sizeof(*app));
    if (!ui_init(&app->ui)) {
        return false;
    }
    if (initial_path && initial_path[0]) {
        return open_file(app, initial_path, false);
    }
    path = ui_choose_file(&app->ui, get_documents_dir(), &create, true);
    if (!path) {
        return false;
    }
    if (!(create ? create_file(app, path, false) : open_file(app, path, false))) {
        free(path);
        return false;
    }
    free(path);
    return true;
}

void app_run(App *app) {
    while (!app->quit) {
        const char *hint = app->status;
        if (app->ui.modifiers == (EDITOR_CTRL | EDITOR_SHIFT)) hint = "Ctrl + Shift";
        else if (app->ui.modifiers == EDITOR_CTRL) hint = "Ctrl";
        else if (app->ui.modifiers == EDITOR_SHIFT) hint = "Shift";
        ui_draw(&app->ui, &app->editor, hint);
        handle_event(app, input_read());
    }
}

void app_destroy(App *app) {
    if (app) {
        ui_destroy(&app->ui);
    }
    if (app && app->file_open) {
        file_buffer_close(&app->buffer);
        app->file_open = false;
    }
}
