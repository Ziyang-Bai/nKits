#include "app.h"

#include "input.h"
#include "settings.h"
#include "ime.h"
#include "../../common/error.h"

#include <libndls.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define L(en, zh) ui_text(en, zh, en)

static const char *buffer_error(const TextBuffer *buffer) {
    static const ErrorText messages[] = {
        {"text offset is outside buffer", "文本偏移超出缓冲区范围", "décalage de texte hors du tampon"},
        {"text buffer size overflow", "文本缓冲区大小溢出", "taille du tampon de texte dépassée"},
        {"not enough memory to grow text", "扩展文本的内存不足", "mémoire insuffisante pour agrandir le texte"},
        {"file read failed", "读取文件失败", "lecture du fichier impossible"},
        {"unknown text encoding", "未知文本编码", "encodage de texte inconnu"},
        {"cannot determine supported file size", "无法获取受支持的文件大小", "impossible de déterminer la taille de fichier prise en charge"},
        {"not enough memory to open file", "打开文件的内存不足", "mémoire insuffisante pour ouvrir le fichier"},
        {"file close failed: ", "关闭文件失败：", "fermeture du fichier impossible : "},
        {"choose an output encoding", "请选择输出编码", "choisir un encodage de sortie"},
        {"delete range is outside text", "删除范围超出文本", "plage à supprimer hors du texte"},
        {"backup already exists: ", "备份已存在：", "la sauvegarde existe déjà : "},
        {"temporary file write failed: ", "写入临时文件失败：", "écriture du fichier temporaire impossible : "},
        {"temporary file flush/close failed: ", "临时文件刷新或关闭失败：", "vidage ou fermeture du fichier temporaire impossible : "},
    };
    static const ErrorText operations[] = {
        {"backup ", "备份：", "sauvegarde : "},
        {"install ", "安装新文件：", "installation du nouveau fichier : "},
        {"restore ", "恢复原文件：", "restauration du fichier original : "},
    };
    static char text[3 * NEDIT_ERROR_MAX];
    const char *error = text_buffer_error(buffer);
    if (ui_language() != UI_CHINESE) return error;
    {
        char encoding[24];
        unsigned long position;
        if (sscanf(error, "invalid %23s sequence at byte %lu", encoding, &position) == 2) {
            snprintf(text, sizeof(text), "%s 编码序列无效，字节位置 %lu", encoding, position);
            return text;
        }
        if (sscanf(error, "U+%lx cannot be saved as %23s", &position, encoding) == 2) {
            snprintf(text, sizeof(text), "U+%04lX 无法保存为 %s", position, encoding);
            return text;
        }
    }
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
    if (!text_buffer_modified(&app->buffer)) {
        set_status(app, L("No changes", "没有更改"));
        return true;
    }
    if (!text_buffer_save(&app->buffer)) {
        ui_message(L("Save failed", "保存失败"), buffer_error(&app->buffer));
        set_status(app, L("Save failed", "保存失败"));
        return false;
    }
    set_status(app, L("Saved", "已保存"));
    return true;
}

static bool resolve_dirty(App *app) {
    int choice;
    if (!app->file_open || !text_buffer_modified(&app->buffer)) return true;
    choice = ui_confirm_save(&app->ui);
    if (choice == 1) return save_file(app);
    return choice == 2;
}

static bool open_file(App *app, const char *path, bool check_dirty) {
    TextBuffer *candidate;
    if (!path || !path[0]) return false;
    if (check_dirty && !resolve_dirty(app)) return false;
    candidate = (TextBuffer *)malloc(sizeof(*candidate));
    if (!candidate) {
        ui_message(L("Open failed", "打开失败"), L("Not enough memory for text buffer", "文本缓冲区内存不足"));
        return false;
    }
    if (!text_buffer_open(candidate, path)) {
        ui_message(L("Open failed", "打开失败"), buffer_error(candidate));
        free(candidate);
        return false;
    }
    if (app->file_open) text_buffer_close(&app->buffer);
    app->buffer = *candidate;
    free(candidate);
    app->file_open = true;
    editor_init(&app->editor, &app->buffer);
    app->pinyin_active = settings_pinyin_first() && ime_available(settings_directory());
    set_status(app, L("Opened %.70s", "已打开 %.70s"), path);
    return true;
}

static bool create_file(App *app, const char *path, bool check_dirty) {
    TextBuffer *candidate;
    if (!path || !path[0]) return false;
    if (check_dirty && !resolve_dirty(app)) return false;
    candidate = (TextBuffer *)malloc(sizeof(*candidate));
    if (!candidate) {
        ui_message(L("Create failed", "创建失败"), L("Not enough memory for text buffer", "文本缓冲区内存不足"));
        return false;
    }
    if (!text_buffer_create(candidate, path)) {
        ui_message(L("Create failed", "创建失败"), buffer_error(candidate));
        free(candidate);
        return false;
    }
    if (app->file_open) text_buffer_close(&app->buffer);
    app->buffer = *candidate;
    free(candidate);
    app->file_open = true;
    editor_init(&app->editor, &app->buffer);
    app->pinyin_active = settings_pinyin_first() && ime_available(settings_directory());
    set_status(app, L("Created %.69s", "已创建 %.69s"), path);
    return true;
}

static void prompt_open(App *app) {
    const char *initial = app->file_open ? text_buffer_path(&app->buffer) : get_documents_dir();
    bool create = false;
    char *path = ui_choose_file(&app->ui, initial, &create, false);
    if (path) {
        if (create) create_file(app, path, true);
        else open_file(app, path, true);
        free(path);
    }
}

static bool prompt_save_as(App *app) {
    bool saved = false;
    char *path = ui_prompt(L("nEdit - Save As", "nEdit - 另存为"), L("Destination path", "目标路径"), text_buffer_path(&app->buffer));
    if (!path) return false;
    if (!text_buffer_save_as(&app->buffer, path)) {
        ui_message(L("Save As failed", "另存失败"), buffer_error(&app->buffer));
        set_status(app, L("Save As failed", "另存失败"));
    } else {
        set_status(app, L("Saved as %.65s", "已另存为 %.65s"), path);
        saved = true;
    }
    free(path);
    return saved;
}

static void prompt_goto(App *app) {
    char initial[24];
    char *line;
    snprintf(initial, sizeof(initial), "%lu", (unsigned long)editor_line_number(&app->editor));
    line = ui_prompt(L("nEdit - Go To", "nEdit - 跳转"), L("Line number", "行号"), initial);
    if (!line) return;
    if (!editor_go_to_line(&app->editor, line)) {
        ui_message(L("Invalid line", "行号无效"), L("Line is malformed or outside the file", "行号格式错误或超出文件范围"));
        set_status(app, L("Go To rejected", "跳转失败"));
    } else {
        set_status(app, L("Moved to line %lu", "已跳至第 %lu 行"), (unsigned long)editor_line_number(&app->editor));
    }
    free(line);
}

static void prompt_new(App *app) {
    char suggested[NEDIT_PATH_MAX];
    char *path;
    snprintf(suggested, sizeof(suggested), "%s/new.txt", get_documents_dir());
    path = ui_prompt(L("nEdit - New File", "nEdit - 新建文件"), L("New file path", "新文件路径"), suggested);
    if (!path) return;
    create_file(app, path, true);
    free(path);
}

static void reload_file(App *app) {
    char path[NEDIT_PATH_MAX];
    if (!resolve_dirty(app)) return;
    strncpy(path, text_buffer_path(&app->buffer), sizeof(path) - 1);
    path[sizeof(path) - 1] = '\0';
    if (open_file(app, path, false)) set_status(app, L("Reloaded", "已重新载入"));
}

static void edit_result(App *app, bool ok) {
    if (ok) app->status[0] = '\0';
    else if (text_buffer_error(&app->buffer)[0])
        set_status(app, "%s", buffer_error(&app->buffer));
}

static void close_file(App *app) {
    text_buffer_close(&app->buffer);
    app->file_open = false;
    memset(&app->editor, 0, sizeof(app->editor));
    app->status[0] = '\0';
}

static void choose_encoding(App *app, bool reopen) {
    TextEncoding encoding = text_buffer_encoding(&app->buffer);
    if (!settings_choose_encoding(&encoding, reopen)) return;
    if (reopen) {
        if (!resolve_dirty(app)) return;
        if (!text_buffer_reload_encoding(&app->buffer, encoding)) {
            ui_message(L("Reopen failed", "重新打开失败"), buffer_error(&app->buffer));
            return;
        }
        editor_init(&app->editor, &app->buffer);
        app->ui.left_x = 0;
    } else {
        if (!text_buffer_set_encoding(&app->buffer, encoding)) {
            ui_message(L("Encoding failed", "编码失败"), buffer_error(&app->buffer));
            return;
        }
        if (!text_buffer_save(&app->buffer)) {
            ui_message(L("Save failed", "保存失败"), buffer_error(&app->buffer));
            return;
        }
    }
    set_status(app, "%s: %s", reopen ? L("Reopened", "已重新打开") : L("Saved", "已保存"), text_encoding_name(encoding));
}

static void handle_event(App *app, InputEvent event) {
    switch (event.action) {
        case INPUT_LEFT: editor_move(&app->editor, EDIT_MOVE_LEFT); break;
        case INPUT_RIGHT: editor_move(&app->editor, EDIT_MOVE_RIGHT); break;
        case INPUT_UP: editor_move(&app->editor, EDIT_MOVE_UP); break;
        case INPUT_DOWN: editor_move(&app->editor, EDIT_MOVE_DOWN); break;
        case INPUT_PAGE_UP: editor_move(&app->editor, EDIT_MOVE_PAGE_UP); break;
        case INPUT_PAGE_DOWN: editor_move(&app->editor, EDIT_MOVE_PAGE_DOWN); break;
        case INPUT_HOME: editor_move(&app->editor, EDIT_MOVE_HOME); break;
        case INPUT_END: editor_move(&app->editor, EDIT_MOVE_END); break;
        case INPUT_DOCUMENT_HOME: editor_move(&app->editor, EDIT_MOVE_DOCUMENT_HOME); break;
        case INPUT_DOCUMENT_END: editor_move(&app->editor, EDIT_MOVE_DOCUMENT_END); break;
        case INPUT_NEW: prompt_new(app); break;
        case INPUT_OPEN: prompt_open(app); break;
        case INPUT_SAVE:
            if (save_file(app)) close_file(app);
            break;
        case INPUT_SAVE_AS:
            if (prompt_save_as(app)) close_file(app);
            break;
        case INPUT_RELOAD: reload_file(app); break;
        case INPUT_IME_NEXT:
            app->pinyin_active = !app->pinyin_active && ime_available(settings_directory());
            set_status(app, L("Input: %s", "输入法：%s"), app->pinyin_active ? L("Pinyin", "拼音") : L("English", "英文"));
            break;
        case INPUT_SETTINGS: settings_show(); break;
        case INPUT_REOPEN_ENCODING: choose_encoding(app, true); break;
        case INPUT_SAVE_ENCODING: choose_encoding(app, false); break;
        case INPUT_GOTO: prompt_goto(app); break;
        case INPUT_NEWLINE: edit_result(app, editor_insert_newline(&app->editor)); break;
        case INPUT_TAB: edit_result(app, editor_insert_tab(&app->editor)); break;
        case INPUT_CAPS_LOCK:
            app->caps_lock = event.character != 0;
            set_status(app, L("CAPS LOCK %s", "大写锁定：%s"), app->caps_lock ? L("ON", "开") : L("OFF", "关"));
            break;
        case INPUT_STICKY_KEYS:
            app->sticky_keys = event.character != 0;
            set_status(app, L("STICKY KEYS %s", "粘滞键：%s"), app->sticky_keys ? L("ON", "开") : L("OFF", "关"));
            break;
        case INPUT_BACKSPACE: edit_result(app, editor_backspace(&app->editor)); break;
        case INPUT_DELETE: edit_result(app, editor_delete(&app->editor)); break;
        case INPUT_SYMBOLS: {
            uint32_t value = ui_choose_symbol(&app->ui);
            if (value) edit_result(app, editor_insert_character(&app->editor, value));
            break;
        }
        case INPUT_MENU: {
            InputEvent choice = {ui_show_menu(&app->ui), 0};
            if (choice.action != INPUT_NONE) handle_event(app, choice);
            break;
        }
        case INPUT_EXIT:
            if (resolve_dirty(app)) close_file(app);
            break;
        case INPUT_CHARACTER: edit_result(app, editor_insert_character(&app->editor, event.character)); break;
        case INPUT_NONE: break;
    }
}

static InputEvent ime_read(void *context) {
    InputEvent event;
    (void)context;
    input_wait();
    event = input_read();
    wait_no_key_pressed();
    return event;
}

static bool ime_commit(void *context, const char *text, size_t length) {
    App *app = context;
    bool ok = text_buffer_insert_span(&app->buffer, app->editor.cursor_offset,
                                      (const uint8_t *)text, length);
    if (ok) {
        app->editor.cursor_offset += length;
        app->editor.preferred_column = editor_column(&app->editor);
        editor_ensure_visible(&app->editor);
    }
    edit_result(app, ok);
    return ok;
}

static bool ime_forward(void *context, InputEvent event) {
    App *app = context;
    handle_event(app, event);
    return app->file_open && !app->quit && app->pinyin_active;
}

static void ime_draw(void *context, const ImeView *view) {
    App *app = context;
    app->ui.composition = view;
    ui_draw(&app->ui, &app->editor, app->status, app->caps_lock, app->sticky_keys);
    app->ui.composition = NULL;
}

bool app_init(App *app, const char *initial_path) {
    memset(app, 0, sizeof(*app));
    if (!ui_init(&app->ui)) return false;
    if (initial_path && initial_path[0]) open_file(app, initial_path, false);
    return true;
}

void app_run(App *app) {
    while (!app->quit) {
        InputEvent event;
        if (!app->file_open) {
            bool create = false;
            char *path = ui_choose_file(&app->ui, get_documents_dir(), &create, true);
            if (!path) {
                app->quit = true;
            } else {
                if (create) create_file(app, path, false);
                else open_file(app, path, false);
                free(path);
            }
            continue;
        }
        if (app->pinyin_active) {
            ImeHost host = {NEDIT_IME_ABI, sizeof(host), app,
                            ime_read, ime_commit, ime_forward, ime_draw};
            int result = ime_run(settings_directory(), &host);
            app->pinyin_active = false;
            if (result < 0) {
                ui_message(L("Pinyin", "拼音"), L("Could not load nedit-pinyin.tns. Install a matching module beside nEdit or at the documents root.", "无法加载 nedit-pinyin.tns。请将匹配的模块放在 nEdit 同目录或文档根目录。"));
                set_status(app, L("Input: English", "输入法：英文"));
            } else if (result == 1) set_status(app, L("Input: English", "输入法：英文"));
            continue;
        }
        ui_draw(&app->ui, &app->editor, app->status,
                app->caps_lock, app->sticky_keys);
        input_wait();
        event = input_read();
        wait_no_key_pressed();
        handle_event(app, event);
    }
}

void app_destroy(App *app) {
    if (!app) return;
    ui_destroy(&app->ui);
    if (app->file_open) {
        text_buffer_close(&app->buffer);
        app->file_open = false;
    }
}
