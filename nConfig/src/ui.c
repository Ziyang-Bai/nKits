#include "ui.h"
#include "config.h"
#include "files.h"
#include "startup.h"
#include "ime.h"
#include "../../common/ui.h"
#include "../../common/browser.h"
#include "../../common/error.h"

#include <libndls.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define L(en, zh) ui_text(en, zh, en)
#define INPUT_CAPACITY ((size_t)USHRT_MAX + 2)

static const char title[] = "nConfig";

typedef struct {
    UiCanvas canvas;
    Config config;
    Startup startup;
    bool loaded;
} App;

typedef struct {
    char **items;
    size_t count;
} Paths;

static void message(const char *text) {
    ui_message(title, text);
    wait_no_key_pressed();
}

static void error_message(const char *error) {
    static const ErrorText errors[] = {
        {"Pinyin settings were not saved; could not restore live settings", "拼音设置未保存，且无法恢复当前设置"},
        {"Pinyin settings were not saved", "拼音设置未保存"},
        {"Could not prepare system input settings", "无法准备系统输入法配置"},
        {"path is too long", "路径过长"},
        {"out of memory", "内存不足"},
        {"cannot read directory: ", "无法读取目录："},
        {"cannot read directory", "无法读取目录"},
        {"Invalid path", "路径无效"},
        {"Cannot read path", "无法读取路径"},
        {"Out of memory", "内存不足"},
        {"Not a file or directory", "路径须为文件或目录"},
        {"Not a file", "路径须为文件"},
        {"Cannot open file", "无法打开文件"},
        {"Cannot read file", "无法读取文件"},
        {"Not a directory", "路径须为目录"},
        {"Cannot create directory", "无法创建目录"},
        {"Path too long", "路径过长"},
        {"Missing source", "来源已移走或删除"},
        {"Too many files", "文件计数超出可表示范围"},
        {"Cannot read directory", "无法读取目录"},
        {"Cannot verify file", "无法校验文件"},
        {"File verification failed", "文件回读校验失败"},
        {"Cannot write file", "无法写入文件"},
        {"Cannot copy file", "无法复制文件"},
        {"Not a recovery file", "恢复路径须为普通文件"},
        {"Cannot clear recovery file", "无法清理恢复文件"},
        {"Recovery file exists", "已有恢复文件，请先恢复或确认清理"},
        {"Backup failed; incomplete recovery file", "备份失败，保留未完成的恢复文件"},
        {"Save and restore failed; backup", "保存与恢复均失败，备份保留在"},
        {"Save failed; original restored", "保存失败，原文件已恢复"},
        {"Save failed; incomplete file remains", "保存失败，未完成文件保留在"},
        {"Save failed", "保存失败"},
        {"Missing backup", "备份文件已移走或删除"},
        {"Restore failed; backup retained", "恢复失败，备份已保留"},
        {"Cannot delete file", "无法删除文件"},
        {"Cannot delete directory", "无法删除目录"},
        {"Cannot close file", "无法关闭文件"},
        {"Destination is inside source", "目标位于来源内部"},
        {"Destination exists", "目标已存在"},
        {"Cannot read destination directory", "无法读取目标目录"},
        {"Copy failed; destination cleanup incomplete", "复制失败，目标清理未完成"},
        {"Invalid documents path", "文档根路径无效"},
        {"Invalid program path", "程序路径无效"},
        {"Protected path", "受保护路径"},
        {"Not a startup item", "请选择启动项"},
        {"Invalid source path", "来源路径无效"},
        {"Not an active startup directory", "请选择活动启动目录"},
        {"Choose a directory outside startup", "请选择两个启动项管理树之外的目录"},
        {"Configuration index too large", "配置索引超出可表示范围"},
        {"Configuration contains NUL bytes; read only", "配置含 NUL 字节，已按只读加载"},
        {"Configuration offsets exceed SDK 16-bit range; read only", "配置偏移超出 SDK 16 位范围，已按只读加载"},
        {"Configuration path too long", "配置路径过长"},
        {"Configuration not loaded", "请先加载配置"},
        {"Invalid configuration key", "配置键名格式无效"},
        {"Invalid configuration value", "配置值格式无效"},
        {"Configuration too large", "配置超出可表示范围"},
        {"Configuration changed on disk; reload before saving", "配置已被其他程序修改，请重新加载后保存"}
    };
    char text[FILENAME_MAX + 256];
    message(ui_language() == UI_CHINESE ? error_translate(error, errors,
        sizeof(errors) / sizeof(*errors), NULL, 0, text, sizeof(text)) : error);
}

static bool confirm(const char *body, const char *action) {
    bool accepted = ui_confirm(title, body, action, L("Cancel", "取消")) == 1;
    wait_no_key_pressed();
    return accepted;
}

static int menu(App *app, const char *heading, const char *const *items, unsigned count, unsigned selected) {
    int choice = ui_menu(&app->canvas, heading, items, count, selected);
    wait_no_key_pressed();
    return choice;
}

static void paths_free(Paths *paths) {
    for (size_t i = 0; i < paths->count; ++i) free(paths->items[i]);
    free(paths->items);
    memset(paths, 0, sizeof(*paths));
}

static bool locate_configs(const char *directory, Paths *paths, char *error, size_t capacity) {
    FileList list;
    if (!files_list(directory, &list)) {
        snprintf(error, capacity, "cannot read directory: %s", directory);
        return false;
    }
    bool ok = true;
    for (size_t i = 0; ok && i < list.count; ++i) {
        char path[FILENAME_MAX];
        if (!browser_join_path(path, sizeof(path), directory, list.items[i].name)) {
            snprintf(error, capacity, "path is too long: %s", directory);
            ok = false;
        } else if (list.items[i].is_directory) {
            ok = locate_configs(path, paths, error, capacity);
        } else if (!strcmp(list.items[i].name, "ndless.cfg.tns")) {
            char **items = realloc(paths->items, (paths->count + 1) * sizeof(*items));
            if (!items) { snprintf(error, capacity, "out of memory"); ok = false; break; }
            paths->items = items;
            items[paths->count] = malloc(strlen(path) + 1);
            if (!items[paths->count]) { snprintf(error, capacity, "out of memory"); ok = false; break; }
            strcpy(items[paths->count++], path);
        }
    }
    files_free(&list);
    return ok;
}

static void load_config(App *app, const char *path) {
    config_free(&app->config);
    app->loaded = config_load(&app->config, path);
    if (!app->loaded || app->config.error[0]) error_message(app->config.error);
}

static void choose_config(App *app) {
    Paths paths = {0};
    char error[FILENAME_MAX + 160] = "", path[FILENAME_MAX];
    if (!locate_configs(app->startup.documents, &paths, error, sizeof(error))) {
        error_message(error);
    } else if (!paths.count) {
        if (browser_join_path(path, sizeof(path), app->startup.documents, "ndless/ndless.cfg.tns")) {
            load_config(app, path);
            message(L("Configuration will be created on the first save.", "首次保存时将创建配置文件。"));
        } else error_message("path is too long");
    } else {
        int choice = 0;
        if (paths.count > 1) {
            message(L("Choose the full path to edit. The resident loader may have cached another copy.",
                      "请选择要编辑的完整路径。驻留 loader 可能已缓存另一份配置。"));
            choice = menu(app, L("Choose configuration file", "选择配置文件"),
                          (const char *const *)paths.items, (unsigned)paths.count, 0);
        }
        if (choice >= 0) load_config(app, paths.items[choice]);
    }
    paths_free(&paths);
}

/* Extra rows remain in the same scrolling list as filesystem entries. */
static int file_menu(App *app, const char *path, const FileList *list,
                     const char *const *actions, unsigned count, unsigned *selected, char *focus) {
    size_t total = list->count + count, top = 0;
    if (focus[0]) {
        *selected = 0;
        for (size_t i = 0; i < list->count; ++i)
            if (!strcmp(list->items[i].name, focus)) { *selected = count + i; break; }
        focus[0] = '\0';
    }
    if (*selected >= total) *selected = 0;
    wait_no_key_pressed();
    for (;;) {
        if (*selected < top) top = *selected;
        if (*selected >= top + UI_VISIBLE_ROWS - 1) top = *selected - (UI_VISIBLE_ROWS - 2);
        ui_canvas_begin(&app->canvas);
        ui_draw_header(app->canvas.gc, &ui_themes[0],
            files_within(path, app->startup.active) ? L("Startup: enabled", "启动项：已启用") :
            files_within(path, app->startup.disabled) ? L("Startup: disabled", "启动项：已停用") : title);
        ui_draw_row_text(app->canvas.gc, path, 8, UI_LIST_Y, 304, Regular9, ui_themes[0].muted);
        for (size_t row = 0; row < UI_VISIBLE_ROWS - 1 && top + row < total; ++row) {
            size_t index = top + row;
            int y = UI_LIST_Y + UI_ROW_HEIGHT * (int)(row + 1);
            if (index < count) ui_draw_row(app->canvas.gc, &ui_themes[0], y, actions[index], index == *selected);
            else {
                const FileItem *item = &list->items[index - count];
                ui_draw_file_row(app->canvas.gc, &ui_themes[0], y, item->name,
                                 item->is_directory, index == *selected);
            }
        }
        ui_draw_footer(app->canvas.gc, &ui_themes[0], L("Enter: open/select  Esc: up/back", "Enter 打开/选择  Esc 上级/返回"));
        ui_canvas_end(&app->canvas);
        lcd_blit(ui_canvas_pixels(&app->canvas), SCR_320x240_565);
        int key = 0;
        while (!key) {
            if (isKeyPressed(KEY_NSPIRE_ESC)) key = 1;
            else if (isKeyPressed(KEY_NSPIRE_UP)) key = 2;
            else if (isKeyPressed(KEY_NSPIRE_DOWN)) key = 3;
            else if (isKeyPressed(KEY_NSPIRE_ENTER) || isKeyPressed(KEY_NSPIRE_RET) ||
                     isKeyPressed(KEY_NSPIRE_CLICK)) key = 4;
            else msleep(25);
        }
        wait_no_key_pressed();
        if (key == 1) return -1;
        if (key == 4 && total) return (int)*selected;
        if (key == 2 && total) *selected = *selected ? *selected - 1 : (unsigned)total - 1;
        if (key == 3 && total) *selected = (*selected + 1) % (unsigned)total;
    }
}

static void file_parent(char *directory, const char *root, char *focus) {
    const char *name = strrchr(directory, '/');
    strcpy(focus, name ? name + 1 : directory);
    browser_parent_directory(directory, root);
}

enum { PICK_FILE, PICK_ANY, PICK_DIRECTORY };

static bool browse(App *app, int mode, char *output) {
    char directory[FILENAME_MAX], focus[FILENAME_MAX] = "";
    if (!browser_initial_directory(directory, sizeof(directory), app->startup.documents,
                                   app->startup.documents)) {
        error_message("cannot read directory");
        return false;
    }
    unsigned selected = 0;
    for (;;) {
        FileList list;
        if (!files_list(directory, &list)) { error_message("cannot read directory"); return false; }
        const char *actions[] = {L("Select this directory", "选择此目录")};
        unsigned count = mode == PICK_FILE ? 0 : 1;
        int choice = file_menu(app, directory, &list, actions, count, &selected, focus);
        bool done = false;
        if (choice < 0) {
            if (!strcmp(directory, app->startup.documents)) { files_free(&list); return false; }
            file_parent(directory, app->startup.documents, focus);
        } else if (count && choice == 0) {
            strcpy(output, directory);
            done = true;
        } else {
            FileItem *item = &list.items[choice - count];
            char path[FILENAME_MAX];
            if (!browser_join_path(path, sizeof(path), directory, item->name)) error_message("path is too long");
            else if (item->is_directory) {
                if (mode == PICK_ANY) {
                    const char *options[] = {L("Enter directory", "进入目录"), L("Select this directory", "选择此目录")};
                    int action = menu(app, path, options, 2, 0);
                    if (action == 1) { strcpy(output, path); done = true; }
                    else if (action == 0) { strcpy(directory, path); selected = 0; }
                } else { strcpy(directory, path); selected = 0; }
            } else if (mode != PICK_DIRECTORY) { strcpy(output, path); done = true; }
        }
        files_free(&list);
        if (done) return true;
    }
}

static bool save_config(App *app) {
    if (files_within(app->config.path, app->startup.active)) {
        message(L("Move the configuration outside the startup tree before saving.", "请先将配置文件移出 startup 启动树，再保存。"));
        char path[FILENAME_MAX];
        strcpy(path, app->config.path);
        load_config(app, path);
        return false;
    }
    if (!config_save(&app->config)) {
        char error[sizeof(app->config.error)], path[FILENAME_MAX];
        strcpy(error, app->config.error);
        strcpy(path, app->config.path);
        error_message(error);
        load_config(app, path);
        return false;
    }
    refresh_docbrowser(0x1B5A);
    if (app->config.error[0]) error_message(app->config.error);
    return true;
}

static bool entry_key(const Config *cfg, size_t index, char *key, size_t capacity) {
    const ConfigEntry *entry = &cfg->entries[index];
    if (entry->key_length >= capacity) return false;
    memcpy(key, cfg->text + entry->key, entry->key_length);
    key[entry->key_length] = 0;
    return true;
}

static void edit_config(App *app, const char *existing, bool association) {
    char *key = malloc(INPUT_CAPACITY), *value = malloc(INPUT_CAPACITY);
    const char *old;
    size_t length;
    if (!key || !value) { error_message("out of memory"); goto finish; }
    key[0] = value[0] = 0;
    if (existing) {
        if (strlen(existing) >= INPUT_CAPACITY ||
            !config_get(&app->config, existing, &old, &length) || length >= INPUT_CAPACITY) {
            message(L("This entry exceeds the input range. View its full contents or delete it.", "此条目超过输入范围，请查看完整内容或删除。"));
            goto finish;
        }
        strcpy(key, association ? existing + 4 : existing);
        memcpy(value, old, length);
        value[length] = 0;
    }
    if (association) {
        const char *choices[] = {L("Choose a .tns program", "选择 .tns 程序"), L("Enter program name", "填写程序基本名")};
        int choice = menu(app, L("Associated program", "关联程序"), choices, 2, 0);
        if (choice < 0) goto finish;
        if (choice == 0) {
            char path[FILENAME_MAX];
            if (!browse(app, PICK_FILE, path)) goto finish;
            char *name = strrchr(path, '/');
            name = name ? name + 1 : path;
            size_t size = strlen(name);
            if (size <= 4 || strcmp(name + size - 4, ".tns")) {
                message(L("Choose a file ending in lowercase .tns.", "请选择以小写 .tns 结尾的文件。"));
                goto finish;
            }
            memcpy(value, name, size - 4);
            value[size - 4] = 0;
        }
    }
    UiField fields[] = {
        {.label = app->config.path, .type = UI_FIELD_LABEL},
        {.label = association ? L("Extension", "扩展名") : L("Key", "键名"),
         .type = existing ? UI_FIELD_LABEL : UI_FIELD_TEXT, .text = key, .capacity = INPUT_CAPACITY},
        {.label = association ? L("Program basename", "程序基本名") : L("Value (empty allowed)", "值（可为空）"),
         .type = UI_FIELD_TEXT, .text = value, .capacity = INPUT_CAPACITY}
    };
    if (existing) fields[1].label = key;
    if (!ui_form(association ? L("File association", "文件关联") : L("Configuration entry", "配置条目"), fields, 3)) goto finish;
    wait_no_key_pressed();
    if (association) {
        if (key[0] == '.') memmove(key, key + 1, strlen(key));
        if (!config_extension_valid(key) || !config_program_valid(value)) {
            message(L("Use a 1-8 byte extension and a single program basename. Preserve case; spaces, dots and separators are invalid in extensions.",
                      "扩展名须为 1–8 字节，程序须为单一基本名。保留大小写；扩展名中请使用字母或数字等有效字符，避开空白、点及路径分隔符。"));
            goto finish;
        }
        size_t size = strlen(key);
        memmove(key + 4, key, size + 1);
        memcpy(key, "ext.", 4);
    } else if (!config_key_valid(key) || !config_value_valid(value)) {
        message(L("Key: nonempty; excludes space, =, #, CR and LF. Value: excludes space, #, CR and LF. Tabs are literal.",
                  "键名须非空，分隔符为空格、=、#、回车和换行；值的分隔符为空格、#、回车和换行。Tab 按字面保存。"));
        goto finish;
    }
    if (!existing && config_get(&app->config, key, &old, &length)) {
        message(L("This key already exists. Edit the effective entry.", "此键已存在，将编辑第一条有效定义。"));
        edit_config(app, key, association);
        goto finish;
    }
    if (!config_set(&app->config, key, value)) error_message(app->config.error);
    else if (save_config(app)) message(association ?
        L("Saved. Applies the next time a document is opened.", "已保存，下次从文档打开文件时生效。") : L("Saved.", "已保存。"));
finish:
    wait_no_key_pressed();
    free(key);
    free(value);
}

static void config_detail(App *app, const char *key, bool association) {
    const char *value;
    size_t length;
    if (!config_get(&app->config, key, &value, &length)) return;
    size_t capacity = strlen(app->config.path) + strlen(key) + length + 128;
    char *body = malloc(capacity);
    if (!body) { error_message("out of memory"); return; }
    snprintf(body, capacity, "%s\n%s\n%.*s", app->config.path, key, (int)length, value);
    message(body);
    free(body);
    const char *items[] = {L("Edit value", "编辑值"), L("Delete all definitions", "删除全部定义"),
                           L("Edit as a generic key", "按通用键值编辑")};
    int choice = menu(app, key, items, association ? 3 : 2, 0);
    if (choice == 0 || choice == 2) edit_config(app, key, association && choice == 0);
    else if (choice == 1) {
        char *text = malloc(strlen(app->config.path) + strlen(key) + 256);
        if (!text) { error_message("out of memory"); return; }
        sprintf(text, L("%s\n%s\nDelete ALL definitions of this key? Trailing comments will be kept.",
                        "%s\n%s\n删除此键的全部定义？行尾注释将保留。"), app->config.path, key);
        bool accepted = confirm(text, L("Delete", "删除"));
        free(text);
        if (accepted) {
            if (!config_remove(&app->config, key)) error_message(app->config.error);
            else save_config(app);
        }
    }
}

static bool recovery_present(App *app) {
    char path[FILENAME_MAX], error[FILENAME_MAX + 160];
    bool exists;
    const char *suffix[] = {".nconfig.backup", ".nconfig.tmp"};
    for (unsigned i = 0; i < 2; ++i) {
        if (snprintf(path, sizeof(path), "%s%s", app->config.path, suffix[i]) >= (int)sizeof(path)) continue;
        if (!files_exists(path, &exists, error, sizeof(error))) { error_message(error); return false; }
        if (exists) return true;
    }
    return false;
}

static void recovery(App *app, bool restore) {
    char body[3 * FILENAME_MAX + 256], error[FILENAME_MAX + 160], path[FILENAME_MAX];
    snprintf(body, sizeof(body), L("%s\n%s.nconfig.backup\n%s.nconfig.tmp\n%s", "%s\n%s.nconfig.backup\n%s.nconfig.tmp\n%s"),
             app->config.path, app->config.path, app->config.path,
             restore ? L("Restore the backup over the current file?", "用备份恢复当前文件？") :
                       L("Keep the current file and delete these recovery files?", "保留当前文件并删除这些恢复文件？"));
    if (!confirm(body, restore ? L("Restore", "恢复") : L("Clear recovery files", "清理恢复文件"))) return;
    if (files_within(app->config.path, app->startup.active)) {
        message(L("Move this configuration outside the startup tree first.", "请先将此配置移出 startup 启动树。"));
        return;
    }
    if (!files_recover(app->config.path, restore, error, sizeof(error))) error_message(error);
    strcpy(path, app->config.path);
    load_config(app, path);
    refresh_docbrowser(0x1B5A);
}

static void config_page(App *app, bool association) {
    if (!app->loaded) { choose_config(app); if (!app->loaded) return; }
    message(app->config.path);
    unsigned selected = 0;
    for (;;) {
        Config *cfg = &app->config;
        size_t count = 1;
        bool recover = recovery_present(app);
        if (recover) count += 2;
        char **items = calloc(cfg->count + count, sizeof(*items));
        size_t *indices = malloc((cfg->count + count) * sizeof(*indices));
        if (!items || !indices) { free(items); free(indices); error_message("out of memory"); return; }
        items[0] = (char *)L("Add", "新增");
        if (recover) {
            items[1] = (char *)L("Restore backup", "恢复备份");
            items[2] = (char *)L("Keep current file and clear recovery files", "保留当前文件并清理恢复文件");
        }
        size_t base = count;
        bool ok = true;
        for (size_t i = 0; i < cfg->effective_count; ++i) {
            ConfigEntry *entry = &cfg->entries[i];
            if (association && (entry->key_length < 4 || memcmp(cfg->text + entry->key, "ext.", 4))) continue;
            bool seen = false;
            size_t duplicates = 0;
            for (size_t j = 0; j < cfg->count; ++j) {
                ConfigEntry *other = &cfg->entries[j];
                if (other->key_length == entry->key_length && !memcmp(cfg->text + entry->key, cfg->text + other->key, entry->key_length)) {
                    if (j < i) seen = true;
                    ++duplicates;
                }
            }
            if (seen) continue;
            size_t size = entry->key_length + 64;
            items[count] = malloc(size);
            if (!items[count]) { ok = false; break; }
            snprintf(items[count], size, "%.*s%s (%u)", (int)entry->key_length, cfg->text + entry->key,
                     duplicates > 1 ? L(" [duplicates]", " [重复]") : "", (unsigned)duplicates);
            indices[count++] = i;
        }
        int choice = ok ? menu(app, association ? L("File associations", "文件关联") : L("All configuration", "全部配置"),
                               (const char *const *)items, (unsigned)count, selected) : -1;
        char *key = NULL;
        if (choice >= (int)base) {
            ConfigEntry *entry = &cfg->entries[indices[choice]];
            key = malloc(entry->key_length + 1);
            if (key) entry_key(cfg, indices[choice], key, entry->key_length + 1);
            else error_message("out of memory");
        }
        for (size_t i = base; i < count; ++i) free(items[i]);
        free(items);
        free(indices);
        if (!ok) error_message("out of memory");
        if (choice < 0) return;
        selected = (unsigned)choice;
        if (choice == 0) edit_config(app, NULL, association);
        else if (recover && choice < 3) recovery(app, choice == 1);
        else if (key) config_detail(app, key, association);
        free(key);
    }
}

static void startup_result(App *app, FilesResult result, const char *source, const char *destination) {
    refresh_docbrowser(0x1B5A);
    if (result == FILES_FAILED) error_message(app->startup.error);
    else if (result == FILES_COPIED) {
        char body[3 * FILENAME_MAX + 400];
        snprintf(body, sizeof(body), "%s\n%s\n%s\n%s", L("Copied; source cleanup incomplete", "已复制，来源清理未完成"),
                 source, destination, app->startup.error);
        message(body);
    } else message(L("Applies at the next Ndless startup scan. Current resident instances continue running.",
                     "下次 Ndless 启动扫描生效，当前驻留实例继续运行。"));
}

static void startup_action(App *app, const char *path, bool active) {
    message(path);
    const char *items[] = {active ? L("Disable", "停用") : L("Restore", "恢复"),
                           L("Move out", "移出"), L("Permanently delete", "永久删除")};
    int choice = menu(app, active ? L("Enabled item", "已启用项") : L("Disabled item", "已停用项"), items, 3, 0);
    if (choice < 0) return;
    size_t count;
    if (!files_count(path, &count, app->startup.error, sizeof(app->startup.error))) { error_message(app->startup.error); return; }
    char destination[FILENAME_MAX], body[2 * FILENAME_MAX + 400];
    if (choice == 2) {
        snprintf(body, sizeof(body), L("%s\nFiles: %u\nPermanently delete the program and ALL files in this directory?",
                                      "%s\n文件数：%u\n永久删除程序及目录内全部文件？"), path, (unsigned)count);
        if (confirm(body, L("Permanently delete", "永久删除"))) {
            if (!startup_delete(&app->startup, path)) error_message(app->startup.error);
            else message(L("Permanently deleted. Current resident instances continue running.", "已永久删除，当前驻留实例继续运行。"));
            refresh_docbrowser(0x1B5A);
        }
        return;
    }
    if (choice == 0) {
        const char *root = active ? app->startup.active : app->startup.disabled;
        const char *target = active ? app->startup.disabled : app->startup.active;
        const char *relative = path + strlen(root);
        if (*relative == '/') ++relative;
        if (!browser_join_path(destination, sizeof(destination), target, relative)) { error_message("path is too long"); return; }
    } else {
        char directory[FILENAME_MAX];
        if (!browse(app, PICK_DIRECTORY, directory)) return;
        const char *name = strrchr(path, '/');
        if (!browser_join_path(destination, sizeof(destination), directory, name ? name + 1 : path)) { error_message("path is too long"); return; }
        snprintf(body, sizeof(body), L("%s\nTo: %s\nFiles: %u\nMove this item? Absolute paths may need updating.",
                                      "%s\n目标：%s\n文件数：%u\n移动此项？硬编码绝对路径可能需要修改。"), path, destination, (unsigned)count);
        if (confirm(body, L("Move", "移动"))) startup_result(app, startup_out(&app->startup, path, directory), path, destination);
        return;
    }
    snprintf(body, sizeof(body), L("%s\nTo: %s\nFiles: %u\n%s", "%s\n目标：%s\n文件数：%u\n%s"), path, destination, (unsigned)count,
             active ? L("Disable this item?", "停用此项？") : L("Restore this item?", "恢复此项？"));
    if (confirm(body, active ? L("Disable", "停用") : L("Restore", "恢复")))
        startup_result(app, startup_toggle(&app->startup, path), path, destination);
}

static void startup_add_ui(App *app, const char *directory) {
    char source[FILENAME_MAX], destination[FILENAME_MAX], body[2 * FILENAME_MAX + 400];
    if (!browse(app, PICK_ANY, source)) return;
    const char *name = strrchr(source, '/');
    if (!browser_join_path(destination, sizeof(destination), directory, name ? name + 1 : source)) { error_message("path is too long"); return; }
    size_t count;
    if (!files_count(source, &count, app->startup.error, sizeof(app->startup.error))) { error_message(app->startup.error); return; }
    snprintf(body, sizeof(body), L("%s\nTo: %s\nFiles: %u\nMove into startup? Ndless recursively attempts every file. Hardcoded absolute paths may need updating.",
                                  "%s\n目标：%s\n文件数：%u\n移动到启动项？Ndless 会递归尝试目录内全部文件，硬编码绝对路径可能需要修改。"),
             source, destination, (unsigned)count);
    if (confirm(body, L("Move", "移动"))) startup_result(app, startup_add(&app->startup, source, directory), source, destination);
}

static void startup_tree(App *app, bool active) {
    const char *root = active ? app->startup.active : app->startup.disabled;
    char directory[FILENAME_MAX], focus[FILENAME_MAX] = "";
    strcpy(directory, root);
    unsigned selected = 0;
    for (;;) {
        FileList list = {0};
        bool exists;
        if (!files_exists(directory, &exists, app->startup.error, sizeof(app->startup.error))) { error_message(app->startup.error); return; }
        if (exists && !files_list(directory, &list)) { error_message("cannot read directory"); return; }
        if (!exists && strcmp(directory, root)) { file_parent(directory, root, focus); continue; }
        const char *actions[2];
        unsigned count = 0;
        if (active) actions[count++] = L("Add here (move file/directory)", "添加到此处（移动文件/目录）");
        if (strcmp(directory, root)) actions[count++] = L("Current directory actions", "当前目录操作");
        if (!list.count && !count) actions[count++] = L("(empty)", "（空）");
        int choice = file_menu(app, directory, &list, actions, count, &selected, focus);
        char path[FILENAME_MAX] = "";
        bool is_directory = false;
        if (choice >= (int)count) {
            FileItem *item = &list.items[choice - count];
            is_directory = item->is_directory;
            if (!browser_join_path(path, sizeof(path), directory, item->name)) error_message("path is too long");
        }
        files_free(&list);
        if (choice < 0) {
            if (!strcmp(directory, root)) return;
            file_parent(directory, root, focus);
        } else if (active && choice == 0) startup_add_ui(app, directory);
        else if (choice < (int)count) {
            if (strcmp(directory, root)) startup_action(app, directory, active);
        } else if (path[0]) {
            if (is_directory) { strcpy(directory, path); selected = 0; }
            else startup_action(app, path, active);
        }
    }
}

static void startup_page(App *app) {
    const char *items[] = {L("Enabled items", "活动项（已启用）"), L("Disabled items", "停用项（已停用）")};
    unsigned selected = 0;
    for (;;) {
        int choice = menu(app, L("Startup", "启动项"), items, 2, selected);
        if (choice < 0) return;
        selected = (unsigned)choice;
        startup_tree(app, choice == 0);
    }
}

static void ime_settings(void) {
    PinyinOptions draft = *ime_options();
    int values[1 + PINYIN_FUZZY_COUNT];
    char labels[PINYIN_FUZZY_COUNT][32];
    UiField fields[1 + PINYIN_FUZZY_COUNT] = {
        {.label = L("Abbreviated Pinyin", "简拼"), .type = UI_FIELD_CHECK, .value = &values[0]}
    };
    values[0] = draft.abbreviation;
    for (unsigned i = 0; i < PINYIN_FUZZY_COUNT; ++i) {
        const PinyinFuzzyPair *pair = &pinyin_fuzzy_pairs[i];
        values[i + 1] = (draft.fuzzy & pair->flag) != 0;
        snprintf(labels[i], sizeof(labels[i]), "%s %s / %s", L("Fuzzy", "模糊音"), pair->first, pair->second);
        fields[i + 1] = (UiField){.label = labels[i], .type = UI_FIELD_CHECK, .value = &values[i + 1]};
    }
    bool saved = ui_form(L("Pinyin settings", "拼音设置"), fields, 1 + PINYIN_FUZZY_COUNT);
    wait_no_key_pressed();
    if (!saved) return;
    draft.abbreviation = values[0] != 0;
    draft.fuzzy = 0;
    for (unsigned i = 0; i < PINYIN_FUZZY_COUNT; ++i)
        if (values[i + 1]) draft.fuzzy |= pinyin_fuzzy_pairs[i].flag;
    const char *error;
    if (!ime_set_options(draft, &error)) error_message(error);
}

static void ime_page(App *app) {
    unsigned selected = 0;
    for (;;) {
        bool enabled = ime_enabled();
        const char *issue = ime_issue();
        const char *items[] = {
            issue ? L("Status: Unavailable", "状态：不可用") :
                enabled ? L("Status: Enabled", "状态：已启用") : L("Status: Disabled", "状态：已停用"),
            issue ? L("Unavailable", "不可用") : enabled ? L("Disable", "停用") : L("Enable", "启用"),
            L("Pinyin settings", "拼音设置"),
            L("Back", "返回")
        };
        int choice = menu(app, L("System Pinyin", "系统拼音"), items, 4, selected);
        if (choice < 0 || choice == 3) return;
        selected = (unsigned)choice;
        if (choice == 0) {
            if (issue) { error_message(issue); continue; }
            message(enabled ?
                L("System Pinyin is enabled and remains available after leaving nConfig.",
                  "系统拼音已启用，退出 nConfig 后仍可使用。") :
                L("System Pinyin is disabled.",
                  "系统拼音已停用。"));
        } else if (choice == 1) {
            if (issue) { error_message(issue); continue; }
            const char *error;
            if (!ime_set_enabled(!enabled, &error)) error_message(error);
        } else if (choice == 2) {
            ime_settings();
        }
    }
}

int nconfig_run(const char *self) {
    App *app = calloc(1, sizeof(*app));
    if (!app) return 1;
    if (!startup_init(&app->startup, get_documents_dir(), self)) {
        error_message(app->startup.error);
        free(app);
        return 1;
    }
    if (!ui_canvas_open(&app->canvas)) { free(app); return 1; }
    choose_config(app);
    const char *items[] = {L("File associations", "文件关联"), L("All configuration", "全部配置"),
        L("Startup", "启动项"), L("System Pinyin", "系统拼音"),
        L("Choose configuration file", "选择配置文件"), L("About", "关于"), L("Exit", "退出")};
    unsigned selected = 0;
    for (;;) {
        int choice = menu(app, title, items, 7, selected);
        if (choice < 0 || choice == 6) break;
        selected = (unsigned)choice;
        if (choice < 2) config_page(app, choice == 0);
        else if (choice == 2) startup_page(app);
        else if (choice == 3) ime_page(app);
        else if (choice == 4) choose_config(app);
        else ui_about(title, L("Ndless configuration, startup files and system Pinyin", "Ndless 配置、启动项与系统拼音管理"), "GPL-3.0-or-later");
        wait_no_key_pressed();
    }
    config_free(&app->config);
    ui_canvas_close(&app->canvas);
    free(app);
    return 0;
}
