#include "ui.h"
#include "config.h"
#include "files.h"
#include "startup.h"
#include "ime.h"
#include "save.h"
#include "power.h"
#include "documents.h"
#include "quick.h"
#include "phrases.h"
#include "../../common/ui.h"
#include "../../common/repeat.h"
#include "../../common/browser.h"
#include "../../common/error.h"
#include "../../common/config_path.h"

#include <libndls.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define L(en, zh, fr) ui_text(en, zh, fr)
#define INPUT_CAPACITY ((size_t)USHRT_MAX + 2)

static const char title[] = "nConfig";

typedef struct {
    UiCanvas canvas;
    Config config;
    Startup startup;
    bool loaded;
    unsigned ndless_row, startup_row, tweaks_row, input_row;
} App;

typedef struct {
    char **items;
    size_t count;
} Paths;

static void message(const char *text) {
    ui_message(title, text);
    wait_no_key_pressed();
}

void nconfig_error(const char *error) {
    static const ErrorText errors[] = {
        {"CX OS 4.5.5.79 / CX II OS 6.4.0.74 / Ndless r2022 required", "需要 CX OS 4.5.5.79 / CX II OS 6.4.0.74 / Ndless r2022", "CX OS 4.5.5.79 / CX II OS 6.4.0.74 / Ndless r2022 requis"},
        {"Invalid resident image", "驻留程序映像无效", "Image résidente invalide"},
        {"OS display timer unsupported", "不支持此系统显示计时器", "Minuteur d’affichage non pris en charge"},
        {"OS one-second timer unsupported", "不支持此系统秒计时器", "Minuteur système non pris en charge"},
        {"OS time callback unsupported", "不支持此系统计时回调", "Rappel temporel non pris en charge"},
        {"Native event queue unsupported", "不支持此系统事件队列", "File d’événements native non prise en charge"},
        {"Native event activity ABI unsupported", "不支持此系统事件活动接口", "Interface d’activité native non prise en charge"},
        {"Display hook conflict; restart calculator", "显示钩子冲突，请重启计算器", "Conflit du point d’entrée d’affichage ; redémarrez la calculatrice"},
        {"Could not prepare nConfig settings", "无法准备 nConfig 配置", "Impossible de préparer les réglages nConfig"},
        {"Save confirmation switch requires CX II OS 6.4.0.74", "保存确认开关需要 CX II OS 6.4.0.74", "Ce réglage nécessite CX II OS 6.4.0.74"},
        {"Save confirmation hook changed during installation", "安装时保存确认钩子发生变化", "Le point d’entrée de confirmation a changé pendant l’installation"},
        {"Save confirmation hook conflict; restart calculator", "保存确认钩子冲突，请重启计算器", "Conflit de confirmation ; redémarrez la calculatrice"},
        {"Save switch was not saved; could not restore confirmation", "开关未保存，且无法恢复保存确认", "Réglage non enregistré ; impossible de rétablir la confirmation"},
        {"Confirmation restored for this session; settings were not saved", "本次会话已恢复保存确认，但设置未保存", "Confirmation rétablie pour cette session ; réglage non enregistré"},
        {"Power off menu was not saved; could not restore the previous menu", "关机菜单设置未保存，且无法恢复原菜单", "Réglage non enregistré ; impossible de rétablir le menu précédent"},
        {"Power off menu removed for this session; settings were not saved", "本次会话已移除关机菜单，但设置未保存", "Entrée retirée pour cette session ; réglage non enregistré"},
        {"Native power off unavailable", "系统关机接口不可用", "Arrêt natif indisponible"},
        {"Native file browser unsupported", "不支持此系统文件浏览器", "Explorateur de fichiers natif non pris en charge"},
        {"Native file browser changed; restart calculator", "系统文件浏览器已更改，请重启计算器", "Explorateur de fichiers natif modifié ; redémarrez la calculatrice"},
        {"Install nedit-pinyin.tns beside nConfig or at the documents root", "请将 nedit-pinyin.tns 放在 nConfig 旁或文档根目录", "Placez nedit-pinyin.tns à côté de nConfig ou à la racine des documents"},
        {"Could not load the system Pinyin module", "无法加载系统拼音模块", "Impossible de charger le module Pinyin système"},
        {"Could not locate nConfig's directory", "无法定位 nConfig 目录", "Impossible de trouver le dossier de nConfig"},
        {"Enabled for this session; settings were not saved", "本次会话已启用，但设置未保存", "Activé pour cette session ; réglage non enregistré"},
        {"Disabled for this session; settings were not saved", "本次会话已停用，但设置未保存", "Désactivé pour cette session ; réglage non enregistré"},
        {"Native input candidate display unavailable", "系统输入候选框不可用", "Affichage natif des candidats indisponible"},
        {"Native text input unsupported", "不支持此系统文本输入", "Saisie native non prise en charge"},
        {"Invalid text input state", "文本输入状态无效", "État de saisie invalide"},
        {"Invalid system input action", "系统输入操作无效", "Action de saisie système invalide"},
        {"Restart calculator to update this program", "请重启计算器以更新此程序", "Redémarrez la calculatrice pour mettre à jour ce programme"},
        {"Restart calculator to update nKits", "请重启计算器以更新 nKits", "Redémarrez la calculatrice pour mettre à jour nKits"},
        {"Resident slots full", "驻留槽位已满", "Aucun emplacement résident disponible"},
        {"OS version unsupported", "不支持此系统版本", "Version du système non prise en charge"},
        {"Resident hook changed during installation", "安装时驻留钩子发生变化", "Le point d’entrée résident a changé pendant l’installation"},
        {"Resident display allocation failed", "无法分配驻留显示内存", "Allocation de l’affichage résident impossible"},
        {"Native callback ABI unsupported", "不支持此系统回调接口", "Interface native de rappel non prise en charge"},
        {"Event hook conflict; restart calculator", "事件钩子冲突，请重启计算器", "Conflit du point d’entrée des événements ; redémarrez la calculatrice"},
        {"One-second hook conflict; restart calculator", "计时钩子冲突，请重启计算器", "Conflit du rappel périodique ; redémarrez la calculatrice"},
        {"Pinyin settings were not saved; could not restore live settings", "拼音设置未保存，且无法恢复当前设置", "Les réglages Pinyin n’ont pas été enregistrés ; impossible de rétablir les réglages actifs"},
        {"Pinyin settings were not saved", "拼音设置未保存", "Les réglages Pinyin n’ont pas été enregistrés"},
        {"Could not prepare system input settings", "无法准备系统输入法配置", "Impossible de préparer les réglages de saisie système"},
        {"path is too long", "路径过长", "chemin trop long"},
        {"out of memory", "内存不足", "mémoire insuffisante"},
        {"cannot read directory: ", "无法读取目录：", "impossible de lire le dossier : "},
        {"cannot read directory", "无法读取目录", "impossible de lire le dossier"},
        {"Invalid path", "路径无效", "Chemin invalide"},
        {"Cannot read path", "无法读取路径", "Impossible de lire le chemin"},
        {"Out of memory", "内存不足", "Mémoire insuffisante"},
        {"Not a file or directory", "路径须为文件或目录", "Ni fichier ni dossier"},
        {"Not a file", "路径须为文件", "Ce n’est pas un fichier"},
        {"Cannot open file", "无法打开文件", "Impossible d’ouvrir le fichier"},
        {"Cannot read file", "无法读取文件", "Impossible de lire le fichier"},
        {"Not a directory", "路径须为目录", "Ce n’est pas un dossier"},
        {"Cannot create directory", "无法创建目录", "Impossible de créer le dossier"},
        {"Path too long", "路径过长", "Chemin trop long"},
        {"Missing source", "来源已移走或删除", "Source absente"},
        {"Too many files", "文件计数超出可表示范围", "Trop de fichiers"},
        {"Cannot read directory", "无法读取目录", "Impossible de lire le dossier"},
        {"Cannot verify file", "无法校验文件", "Impossible de vérifier le fichier"},
        {"File verification failed", "文件回读校验失败", "Échec de vérification du fichier"},
        {"Cannot write file", "无法写入文件", "Impossible d’écrire le fichier"},
        {"Cannot copy file", "无法复制文件", "Impossible de copier le fichier"},
        {"Not a recovery file", "恢复路径须为普通文件", "Ce n’est pas un fichier de récupération"},
        {"Cannot clear recovery file", "无法清理恢复文件", "Impossible d’effacer le fichier de récupération"},
        {"Recovery file exists", "已有恢复文件，请先恢复或确认清理", "Un fichier de récupération existe"},
        {"Backup failed; incomplete recovery file", "备份失败，保留未完成的恢复文件", "Échec de sauvegarde ; fichier de récupération incomplet"},
        {"Save and restore failed; backup", "保存与恢复均失败，备份保留在", "Échec d’enregistrement et de restauration ; sauvegarde"},
        {"Save failed; original restored", "保存失败，原文件已恢复", "Échec d’enregistrement ; original restauré"},
        {"Save failed; incomplete file remains", "保存失败，未完成文件保留在", "Échec d’enregistrement ; fichier incomplet conservé"},
        {"Save failed", "保存失败", "Échec d’enregistrement"},
        {"Missing backup", "备份文件已移走或删除", "Sauvegarde absente"},
        {"Restore failed; backup retained", "恢复失败，备份已保留", "Échec de restauration ; sauvegarde conservée"},
        {"Cannot delete file", "无法删除文件", "Impossible de supprimer le fichier"},
        {"Cannot delete directory", "无法删除目录", "Impossible de supprimer le dossier"},
        {"Cannot close file", "无法关闭文件", "Impossible de fermer le fichier"},
        {"Destination is inside source", "目标位于来源内部", "La destination est dans la source"},
        {"Destination exists", "目标已存在", "La destination existe"},
        {"Cannot read destination directory", "无法读取目标目录", "Impossible de lire le dossier de destination"},
        {"Copy failed; destination cleanup incomplete", "复制失败，目标清理未完成", "Échec de copie ; nettoyage de la destination incomplet"},
        {"Invalid documents path", "文档根路径无效", "Chemin des documents invalide"},
        {"Invalid program path", "程序路径无效", "Chemin du programme invalide"},
        {"Protected path", "受保护路径", "Chemin protégé"},
        {"Not a startup item", "请选择启动项", "Ce n’est pas un élément de démarrage"},
        {"Invalid source path", "来源路径无效", "Chemin source invalide"},
        {"Not an active startup directory", "请选择活动启动目录", "Ce n’est pas un dossier de démarrage actif"},
        {"Choose a directory outside startup", "请选择两个启动项管理树之外的目录", "Choisissez un dossier hors du démarrage"},
        {"Configuration index too large", "配置索引超出可表示范围", "Index de configuration trop grand"},
        {"Configuration contains NUL bytes; read only", "配置含 NUL 字节，已按只读加载", "La configuration contient des octets NUL ; lecture seule"},
        {"Configuration offsets exceed SDK 16-bit range; read only", "配置偏移超出 SDK 16 位范围，已按只读加载", "Les positions dépassent la limite 16 bits du SDK ; lecture seule"},
        {"Configuration path too long", "配置路径过长", "Chemin de configuration trop long"},
        {"Configuration not loaded", "请先加载配置", "Configuration non chargée"},
        {"Invalid configuration key", "配置键名格式无效", "Clé de configuration invalide"},
        {"Invalid configuration value", "配置值格式无效", "Valeur de configuration invalide"},
        {"Configuration too large", "配置超出可表示范围", "Configuration trop grande"},
        {"Configuration changed on disk; reload before saving", "配置已被其他程序修改，请重新加载后保存", "La configuration a changé sur disque ; rechargez avant d’enregistrer"}
    };
    char text[FILENAME_MAX + 256];
    message(ui_language() != UI_ENGLISH ? error_translate(error, errors,
        sizeof(errors) / sizeof(*errors), NULL, 0, text, sizeof(text)) : error);
}

static bool confirm(const char *body, const char *action) {
    bool accepted = ui_confirm(title, body, action, L("Cancel", "取消", "Annuler")) == 1;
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
    if (!app->loaded || app->config.error[0]) nconfig_error(app->config.error);
}

static void choose_config(App *app) {
    Paths paths = {0};
    char error[FILENAME_MAX + 160] = "", path[FILENAME_MAX];
    if (!locate_configs(app->startup.documents, &paths, error, sizeof(error))) {
        nconfig_error(error);
    } else if (!paths.count) {
        if (browser_join_path(path, sizeof(path), app->startup.documents, "ndless/ndless.cfg.tns")) {
            load_config(app, path);
            message(L("Configuration will be created on the first save.", "首次保存时将创建配置文件。", "Le fichier de configuration sera créé au premier enregistrement."));
        } else nconfig_error("path is too long");
    } else {
        int choice = 0;
        if (paths.count > 1) {
            message(L("Choose the full path to edit. The resident loader may have cached another copy.", "请选择要编辑的完整路径。驻留 loader 可能已缓存另一份配置。", "Choisissez le chemin complet à modifier. Le chargeur résident peut avoir une autre copie en cache."));
            choice = menu(app, L("Choose configuration file", "选择配置文件", "Choisir le fichier de configuration"),
                          (const char *const *)paths.items, (unsigned)paths.count, 0);
        }
        if (choice >= 0) load_config(app, paths.items[choice]);
    }
    paths_free(&paths);
}

/* Extra rows remain in the same scrolling list as filesystem entries. */
static int file_menu(UiCanvas *canvas, const Startup *startup, const char *path, const FileList *list,
                     const char *const *actions, unsigned count, unsigned *selected, char *focus) {
    size_t total = list->count + count, top = 0;
    const char *heading = title;
    if (startup && files_within(path, startup->active))
        heading = L("Startup: enabled", "启动项：已启用", "Démarrage : activé");
    else if (startup && files_within(path, startup->disabled))
        heading = L("Startup: disabled", "启动项：已停用", "Démarrage : désactivé");
    if (focus[0]) {
        *selected = 0;
        for (size_t i = 0; i < list->count; ++i)
            if (!strcmp(list->items[i].name, focus)) { *selected = count + i; break; }
        focus[0] = '\0';
    }
    if (*selected >= total) *selected = 0;
    enum { BACK = 1, UP, DOWN, ACCEPT };
    KeyRepeat repeat = {0};
    wait_no_key_pressed();
    for (;;) {
        if (*selected < top) top = *selected;
        if (*selected >= top + UI_VISIBLE_ROWS - 1) top = *selected - (UI_VISIBLE_ROWS - 2);
        ui_canvas_begin(canvas);
        ui_draw_header(canvas->gc, &ui_themes[0], heading);
        ui_draw_row_text(canvas->gc, path, 8, UI_LIST_Y, 304, Regular9, ui_themes[0].muted);
        for (size_t row = 0; row < UI_VISIBLE_ROWS - 1 && top + row < total; ++row) {
            size_t index = top + row;
            int y = UI_LIST_Y + UI_ROW_HEIGHT * (int)(row + 1);
            if (index < count) ui_draw_row(canvas->gc, &ui_themes[0], y, actions[index], index == *selected);
            else {
                const FileItem *item = &list->items[index - count];
                ui_draw_file_row(canvas->gc, &ui_themes[0], y, item->name,
                                 item->is_directory, index == *selected);
            }
        }
        ui_draw_footer(canvas->gc, &ui_themes[0], L("Enter: open/select  Esc: up/back", "Enter 打开/选择  Esc 上级/返回", "Entrée : ouvrir/choisir  Échap : parent/retour"));
        ui_canvas_end(canvas);
        lcd_blit(ui_canvas_pixels(canvas), SCR_320x240_565);
        int key;
        for (unsigned elapsed = 0; ; elapsed = 20) {
            if (isKeyPressed(KEY_NSPIRE_ESC)) key = BACK;
            else if (isKeyPressed(KEY_NSPIRE_UP)) key = UP;
            else if (isKeyPressed(KEY_NSPIRE_DOWN)) key = DOWN;
            else if (isKeyPressed(KEY_NSPIRE_ENTER) || isKeyPressed(KEY_NSPIRE_RET) ||
                     isKeyPressed(KEY_NSPIRE_CLICK)) key = ACCEPT;
            else key = 0;
            if (key_repeat(&repeat, key, key == UP || key == DOWN, elapsed)) break;
            msleep(20);
        }
        if (key == BACK || (key == ACCEPT && total)) {
            wait_no_key_pressed();
            return key == BACK ? -1 : (int)*selected;
        }
        if (key == UP && total) *selected = *selected ? *selected - 1 : (unsigned)total - 1;
        if (key == DOWN && total) *selected = (*selected + 1) % (unsigned)total;
    }
}

static void file_parent(char *directory, const char *root, char *focus) {
    const char *name = strrchr(directory, '/');
    strcpy(focus, name ? name + 1 : directory);
    browser_parent_directory(directory, root);
}

enum { PICK_FILE, PICK_ANY, PICK_DIRECTORY };

static bool browse(UiCanvas *canvas, const Startup *startup, int mode, char *output) {
    char directory[FILENAME_MAX], focus[FILENAME_MAX] = "";
    const char *root = startup ? startup->documents : config_documents(get_documents_dir());
    if (!root || !browser_initial_directory(directory, sizeof(directory), root, root)) {
        nconfig_error("cannot read directory");
        return false;
    }
    unsigned selected = 0;
    for (;;) {
        FileList list;
        if (!files_list(directory, &list)) { nconfig_error("cannot read directory"); return false; }
        const char *actions[] = {L("Select this directory", "选择此目录", "Choisir ce dossier")};
        unsigned count = mode == PICK_FILE ? 0 : 1;
        int choice = file_menu(canvas, startup, directory, &list, actions, count, &selected, focus);
        bool done = false;
        if (choice < 0) {
            if (!strcmp(directory, root)) { files_free(&list); return false; }
            file_parent(directory, root, focus);
        } else if (count && choice == 0) {
            strcpy(output, directory);
            done = true;
        } else {
            FileItem *item = &list.items[choice - count];
            char path[FILENAME_MAX];
            if (!browser_join_path(path, sizeof(path), directory, item->name)) nconfig_error("path is too long");
            else if (item->is_directory) {
                if (mode == PICK_ANY) {
                    const char *options[] = {L("Enter directory", "进入目录", "Ouvrir le dossier"), L("Select this directory", "选择此目录", "Choisir ce dossier")};
                    int action = ui_menu(canvas, path, options, 2, 0);
                    wait_no_key_pressed();
                    if (action == 1) { strcpy(output, path); done = true; }
                    else if (action == 0) { strcpy(directory, path); selected = 0; }
                } else { strcpy(directory, path); selected = 0; }
            } else if (mode != PICK_DIRECTORY) { strcpy(output, path); done = true; }
        }
        files_free(&list);
        if (done) return true;
    }
}

bool nconfig_pick_file(char *path) {
    UiCanvas canvas;
    if (!ui_canvas_open(&canvas)) {
        message(L("Cannot open file picker.", "无法打开文件选择器。", "Impossible d’ouvrir le sélecteur de fichiers."));
        return false;
    }
    bool picked = browse(&canvas, NULL, PICK_FILE, path);
    ui_canvas_close(&canvas);
    return picked;
}

static bool save_config(App *app) {
    if (files_within(app->config.path, app->startup.active)) {
        message(L("Move the configuration outside the startup tree before saving.", "请先将配置文件移出 startup 启动树，再保存。", "Déplacez la configuration hors du dossier de démarrage avant de l’enregistrer."));
        char path[FILENAME_MAX];
        strcpy(path, app->config.path);
        load_config(app, path);
        return false;
    }
    if (!config_save(&app->config)) {
        char error[sizeof(app->config.error)], path[FILENAME_MAX];
        strcpy(error, app->config.error);
        strcpy(path, app->config.path);
        nconfig_error(error);
        load_config(app, path);
        return false;
    }
    refresh_docbrowser(0x1B5A);
    if (app->config.error[0]) nconfig_error(app->config.error);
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
    if (!key || !value) { nconfig_error("out of memory"); goto finish; }
    key[0] = value[0] = 0;
    if (existing) {
        if (strlen(existing) >= INPUT_CAPACITY ||
            !config_get(&app->config, existing, &old, &length) || length >= INPUT_CAPACITY) {
            message(L("This entry exceeds the input range. View its full contents or delete it.", "此条目超过输入范围，请查看完整内容或删除。", "Cette entrée dépasse la limite de saisie. Affichez son contenu complet ou supprimez-la."));
            goto finish;
        }
        strcpy(key, association ? existing + 4 : existing);
        memcpy(value, old, length);
        value[length] = 0;
    }
    if (association) {
        const char *choices[] = {L("Choose a .tns program", "选择 .tns 程序", "Choisir un programme .tns"), L("Enter program name", "填写程序基本名", "Saisir le nom du programme")};
        int choice = menu(app, L("Associated program", "关联程序", "Programme associé"), choices, 2, 0);
        if (choice < 0) goto finish;
        if (choice == 0) {
            char path[FILENAME_MAX];
            if (!browse(&app->canvas, &app->startup, PICK_FILE, path)) goto finish;
            char *name = strrchr(path, '/');
            name = name ? name + 1 : path;
            size_t size = strlen(name);
            if (size <= 4 || strcmp(name + size - 4, ".tns")) {
                message(L("Choose a file ending in lowercase .tns.", "请选择以小写 .tns 结尾的文件。", "Choisissez un fichier se terminant par .tns en minuscules."));
                goto finish;
            }
            memcpy(value, name, size - 4);
            value[size - 4] = 0;
        }
    }
    UiField fields[] = {
        {.label = app->config.path, .type = UI_FIELD_LABEL},
        {.label = association ? L("Extension", "扩展名", "Extension") : L("Key", "键名", "Clé"),
         .type = existing ? UI_FIELD_LABEL : UI_FIELD_TEXT, .text = key, .capacity = INPUT_CAPACITY},
        {.label = association ? L("Program basename", "程序基本名", "Nom du programme sans extension") : L("Value (empty allowed)", "值（可为空）", "Valeur (vide autorisé)"),
         .type = UI_FIELD_TEXT, .text = value, .capacity = INPUT_CAPACITY}
    };
    if (existing) fields[1].label = key;
    if (!ui_form(association ? L("File association", "文件关联", "Association de fichiers") : L("Configuration entry", "配置条目", "Entrée de configuration"), fields, 3)) goto finish;
    wait_no_key_pressed();
    if (association) {
        if (key[0] == '.') memmove(key, key + 1, strlen(key));
        if (!config_extension_valid(key) || !config_program_valid(value)) {
            message(L("Use a 1-8 byte extension and a single program basename. Preserve case; spaces, dots and separators are invalid in extensions.", "扩展名须为 1–8 字节，程序须为单一基本名。保留大小写；扩展名中请使用字母或数字等有效字符，避开空白、点及路径分隔符。", "Utilisez une extension de 1 à 8 octets et un nom de programme sans chemin. Respectez la casse ; espaces, points et séparateurs sont interdits dans les extensions."));
            goto finish;
        }
        size_t size = strlen(key);
        memmove(key + 4, key, size + 1);
        memcpy(key, "ext.", 4);
    } else if (!config_key_valid(key) || !config_value_valid(value)) {
        message(L("Key: nonempty; excludes space, =, #, CR and LF. Value: excludes space, #, CR and LF. Tabs are literal.", "键名须非空，分隔符为空格、=、#、回车和换行；值的分隔符为空格、#、回车和换行。Tab 按字面保存。", "Clé non vide, sans espace, =, #, CR ni LF. Valeur sans espace, #, CR ni LF. Les tabulations sont conservées."));
        goto finish;
    }
    if (!existing && config_get(&app->config, key, &old, &length)) {
        message(L("This key already exists. Edit the effective entry.", "此键已存在，将编辑第一条有效定义。", "Cette clé existe déjà. Modifiez l’entrée effective."));
        edit_config(app, key, association);
        goto finish;
    }
    if (!config_set(&app->config, key, value)) nconfig_error(app->config.error);
    else if (save_config(app)) message(association ?
        L("Saved. Applies the next time a document is opened.", "已保存，下次从文档打开文件时生效。", "Enregistré. Prend effet à la prochaine ouverture d’un document.") : L("Saved.", "已保存。", "Enregistré."));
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
    if (!body) { nconfig_error("out of memory"); return; }
    snprintf(body, capacity, "%s\n%s\n%.*s", app->config.path, key, (int)length, value);
    message(body);
    free(body);
    const char *items[] = {L("Edit value", "编辑值", "Modifier la valeur"), L("Delete all definitions", "删除全部定义", "Supprimer toutes les définitions"),
                           L("Edit as a generic key", "按通用键值编辑", "Modifier comme clé générique")};
    int choice = menu(app, key, items, association ? 3 : 2, 0);
    if (choice == 0 || choice == 2) edit_config(app, key, association && choice == 0);
    else if (choice == 1) {
        char *text = malloc(strlen(app->config.path) + strlen(key) + 256);
        if (!text) { nconfig_error("out of memory"); return; }
        sprintf(text, L("%s\n%s\nDelete ALL definitions of this key? Trailing comments will be kept.", "%s\n%s\n删除此键的全部定义？行尾注释将保留。", "%s\n%s\nSupprimer TOUTES les définitions de cette clé ? Les commentaires de fin de ligne seront conservés."), app->config.path, key);
        bool accepted = confirm(text, L("Delete", "删除", "Supprimer"));
        free(text);
        if (accepted) {
            if (!config_remove(&app->config, key)) nconfig_error(app->config.error);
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
        if (!files_exists(path, &exists, error, sizeof(error))) { nconfig_error(error); return false; }
        if (exists) return true;
    }
    return false;
}

static void recovery(App *app, bool restore) {
    char body[3 * FILENAME_MAX + 256], error[FILENAME_MAX + 160], path[FILENAME_MAX];
    snprintf(body, sizeof(body), L("%s\n%s.nconfig.backup\n%s.nconfig.tmp\n%s", "%s\n%s.nconfig.backup\n%s.nconfig.tmp\n%s", "%s\n%s.nconfig.backup\n%s.nconfig.tmp\n%s"),
             app->config.path, app->config.path, app->config.path,
             restore ? L("Restore the backup over the current file?", "用备份恢复当前文件？", "Remplacer le fichier actuel par la sauvegarde ?") :
                       L("Keep the current file and delete these recovery files?", "保留当前文件并删除这些恢复文件？", "Conserver le fichier actuel et supprimer ces fichiers de récupération ?"));
    if (!confirm(body, restore ? L("Restore", "恢复", "Restaurer") : L("Clear recovery files", "清理恢复文件", "Effacer les fichiers de récupération"))) return;
    if (files_within(app->config.path, app->startup.active)) {
        message(L("Move this configuration outside the startup tree first.", "请先将此配置移出 startup 启动树。", "Déplacez d’abord cette configuration hors du dossier de démarrage."));
        return;
    }
    if (!files_recover(app->config.path, restore, error, sizeof(error))) nconfig_error(error);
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
        if (!items || !indices) { free(items); free(indices); nconfig_error("out of memory"); return; }
        items[0] = (char *)L("Add", "新增", "Ajouter");
        if (recover) {
            items[1] = (char *)L("Restore backup", "恢复备份", "Restaurer la sauvegarde");
            items[2] = (char *)L("Keep current file and clear recovery files", "保留当前文件并清理恢复文件", "Conserver le fichier actuel et effacer les fichiers de récupération");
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
                     duplicates > 1 ? L(" [duplicates]", " [重复]", " [doublons]") : "", (unsigned)duplicates);
            indices[count++] = i;
        }
        int choice = ok ? menu(app, association ? L("File associations", "文件关联", "Associations de fichiers") : L("All configuration", "全部配置", "Toute la configuration"),
                               (const char *const *)items, (unsigned)count, selected) : -1;
        char *key = NULL;
        if (choice >= (int)base) {
            ConfigEntry *entry = &cfg->entries[indices[choice]];
            key = malloc(entry->key_length + 1);
            if (key) entry_key(cfg, indices[choice], key, entry->key_length + 1);
            else nconfig_error("out of memory");
        }
        for (size_t i = base; i < count; ++i) free(items[i]);
        free(items);
        free(indices);
        if (!ok) nconfig_error("out of memory");
        if (choice < 0) return;
        selected = (unsigned)choice;
        if (choice == 0) edit_config(app, NULL, association);
        else if (recover && choice < 3) recovery(app, choice == 1);
        else if (key) config_detail(app, key, association);
        free(key);
    }
}

static void ndless_page(App *app, const char *heading) {
    const char *items[] = {
        L("File associations", "文件关联", "Associations de fichiers"),
        L("All configuration", "全部配置", "Toute la configuration"),
        L("Choose configuration file", "选择配置文件", "Choisir le fichier de configuration")
    };
    for (;;) {
        int choice = menu(app, heading, items, 3, app->ndless_row);
        if (choice < 0) return;
        app->ndless_row = (unsigned)choice;
        if (choice == 2) choose_config(app);
        else config_page(app, choice == 0);
    }
}

static void startup_result(App *app, FilesResult result, const char *source, const char *destination) {
    refresh_docbrowser(0x1B5A);
    if (result == FILES_FAILED) nconfig_error(app->startup.error);
    else if (result == FILES_COPIED) {
        char body[3 * FILENAME_MAX + 400];
        snprintf(body, sizeof(body), "%s\n%s\n%s\n%s", L("Copied; source cleanup incomplete", "已复制，来源清理未完成", "Copié ; nettoyage de la source incomplet"),
                 source, destination, app->startup.error);
        message(body);
    } else message(L("Applies at the next Ndless startup scan. Current resident instances continue running.", "下次 Ndless 启动扫描生效，当前驻留实例继续运行。", "Prend effet au prochain démarrage de Ndless. Les instances résidentes restent actives."));
}

static void startup_action(App *app, const char *path, bool active) {
    message(path);
    const char *items[] = {active ? L("Disable", "停用", "Désactiver") : L("Restore", "恢复", "Restaurer"),
                           L("Move out", "移出", "Déplacer hors du démarrage"), L("Permanently delete", "永久删除", "Supprimer définitivement")};
    int choice = menu(app, active ? L("Enabled item", "已启用项", "Élément activé") : L("Disabled item", "已停用项", "Élément désactivé"), items, 3, 0);
    if (choice < 0) return;
    size_t count;
    if (!files_count(path, &count, app->startup.error, sizeof(app->startup.error))) { nconfig_error(app->startup.error); return; }
    char destination[FILENAME_MAX], body[2 * FILENAME_MAX + 400];
    if (choice == 2) {
        snprintf(body, sizeof(body), L("%s\nFiles: %u\nPermanently delete the program and ALL files in this directory?", "%s\n文件数：%u\n永久删除程序及目录内全部文件？", "%s\nFichiers : %u\nSupprimer définitivement le programme et TOUS les fichiers de ce dossier ?"), path, (unsigned)count);
        if (confirm(body, L("Permanently delete", "永久删除", "Supprimer définitivement"))) {
            if (!startup_delete(&app->startup, path)) nconfig_error(app->startup.error);
            else message(L("Permanently deleted. Current resident instances continue running.", "已永久删除，当前驻留实例继续运行。", "Supprimé définitivement. Les instances résidentes restent actives."));
            refresh_docbrowser(0x1B5A);
        }
        return;
    }
    if (choice == 0) {
        const char *root = active ? app->startup.active : app->startup.disabled;
        const char *target = active ? app->startup.disabled : app->startup.active;
        const char *relative = path + strlen(root);
        if (*relative == '/') ++relative;
        if (!browser_join_path(destination, sizeof(destination), target, relative)) { nconfig_error("path is too long"); return; }
    } else {
        char directory[FILENAME_MAX];
        if (!browse(&app->canvas, &app->startup, PICK_DIRECTORY, directory)) return;
        const char *name = strrchr(path, '/');
        if (!browser_join_path(destination, sizeof(destination), directory, name ? name + 1 : path)) { nconfig_error("path is too long"); return; }
        snprintf(body, sizeof(body), L("%s\nTo: %s\nFiles: %u\nMove this item? Absolute paths may need updating.", "%s\n目标：%s\n文件数：%u\n移动此项？硬编码绝对路径可能需要修改。", "%s\nVers : %s\nFichiers : %u\nDéplacer cet élément ? Les chemins absolus peuvent nécessiter une mise à jour."), path, destination, (unsigned)count);
        if (confirm(body, L("Move", "移动", "Déplacer"))) startup_result(app, startup_out(&app->startup, path, directory), path, destination);
        return;
    }
    snprintf(body, sizeof(body), L("%s\nTo: %s\nFiles: %u\n%s", "%s\n目标：%s\n文件数：%u\n%s", "%s\nVers : %s\nFichiers : %u\n%s"), path, destination, (unsigned)count,
             active ? L("Disable this item?", "停用此项？", "Désactiver cet élément ?") : L("Restore this item?", "恢复此项？", "Restaurer cet élément ?"));
    if (confirm(body, active ? L("Disable", "停用", "Désactiver") : L("Restore", "恢复", "Restaurer")))
        startup_result(app, startup_toggle(&app->startup, path), path, destination);
}

static void startup_add_ui(App *app, const char *directory) {
    char source[FILENAME_MAX], destination[FILENAME_MAX], body[2 * FILENAME_MAX + 400];
    if (!browse(&app->canvas, &app->startup, PICK_ANY, source)) return;
    const char *name = strrchr(source, '/');
    if (!browser_join_path(destination, sizeof(destination), directory, name ? name + 1 : source)) { nconfig_error("path is too long"); return; }
    size_t count;
    if (!files_count(source, &count, app->startup.error, sizeof(app->startup.error))) { nconfig_error(app->startup.error); return; }
    snprintf(body, sizeof(body), L("%s\nTo: %s\nFiles: %u\nMove into startup? Ndless recursively attempts every file. Hardcoded absolute paths may need updating.", "%s\n目标：%s\n文件数：%u\n移动到启动项？Ndless 会递归尝试目录内全部文件，硬编码绝对路径可能需要修改。", "%s\nVers : %s\nFichiers : %u\nDéplacer au démarrage ? Ndless essaie récursivement chaque fichier. Les chemins absolus peuvent nécessiter une mise à jour."),
             source, destination, (unsigned)count);
    if (confirm(body, L("Move", "移动", "Déplacer"))) startup_result(app, startup_add(&app->startup, source, directory), source, destination);
}

static void startup_tree(App *app, bool active) {
    const char *root = active ? app->startup.active : app->startup.disabled;
    char directory[FILENAME_MAX], focus[FILENAME_MAX] = "";
    strcpy(directory, root);
    unsigned selected = 0;
    for (;;) {
        FileList list = {0};
        bool exists;
        if (!files_exists(directory, &exists, app->startup.error, sizeof(app->startup.error))) { nconfig_error(app->startup.error); return; }
        if (exists && !files_list(directory, &list)) { nconfig_error("cannot read directory"); return; }
        if (!exists && strcmp(directory, root)) { file_parent(directory, root, focus); continue; }
        const char *actions[2];
        unsigned count = 0;
        if (active) actions[count++] = L("Add here (move file/directory)", "添加到此处（移动文件/目录）", "Ajouter ici (déplacer fichier/dossier)");
        if (strcmp(directory, root)) actions[count++] = L("Current directory actions", "当前目录操作", "Actions du dossier actuel");
        if (!list.count && !count) actions[count++] = L("(empty)", "（空）", "(vide)");
        int choice = file_menu(&app->canvas, &app->startup, directory, &list, actions, count, &selected, focus);
        char path[FILENAME_MAX] = "";
        bool is_directory = false;
        if (choice >= (int)count) {
            FileItem *item = &list.items[choice - count];
            is_directory = item->is_directory;
            if (!browser_join_path(path, sizeof(path), directory, item->name)) nconfig_error("path is too long");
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

static void startup_page(App *app, const char *heading) {
    const char *items[] = {L("Enabled items", "活动项（已启用）", "Éléments activés"), L("Disabled items", "停用项（已停用）", "Éléments désactivés")};
    for (;;) {
        int choice = menu(app, heading, items, 2, app->startup_row);
        if (choice < 0) return;
        app->startup_row = (unsigned)choice;
        startup_tree(app, choice == 0);
    }
}

static void ime_settings(void) {
    PinyinOptions draft = *ime_options();
    int values[1 + PINYIN_FUZZY_COUNT];
    char labels[PINYIN_FUZZY_COUNT][32];
    UiField fields[1 + PINYIN_FUZZY_COUNT] = {
        {.label = L("Abbreviated Pinyin", "简拼", "Pinyin abrégé"), .type = UI_FIELD_CHECK, .value = &values[0]}
    };
    values[0] = draft.abbreviation;
    for (unsigned i = 0; i < PINYIN_FUZZY_COUNT; ++i) {
        const PinyinFuzzyPair *pair = &pinyin_fuzzy_pairs[i];
        values[i + 1] = (draft.fuzzy & pair->flag) != 0;
        snprintf(labels[i], sizeof(labels[i]), "%s %s / %s", L("Fuzzy", "模糊音", "Approximation"), pair->first, pair->second);
        fields[i + 1] = (UiField){.label = labels[i], .type = UI_FIELD_CHECK, .value = &values[i + 1]};
    }
    bool saved = ui_form(L("Pinyin settings", "拼音设置", "Réglages Pinyin"), fields, 1 + PINYIN_FUZZY_COUNT);
    wait_no_key_pressed();
    if (!saved) return;
    draft.abbreviation = values[0] != 0;
    draft.fuzzy = 0;
    for (unsigned i = 0; i < PINYIN_FUZZY_COUNT; ++i)
        if (values[i + 1]) draft.fuzzy |= pinyin_fuzzy_pairs[i].flag;
    const char *error;
    if (!ime_set_options(draft, &error)) nconfig_error(error);
}

static void ime_page(App *app) {
    unsigned selected = 0;
    for (;;) {
        bool enabled = ime_enabled();
        const char *issue = ime_issue();
        const char *items[] = {
            issue ? L("Status: Unavailable", "状态：不可用", "État : indisponible") :
                enabled ? L("Status: Enabled", "状态：已启用", "État : activé") : L("Status: Disabled", "状态：已停用", "État : désactivé"),
            issue ? L("Unavailable", "不可用", "Indisponible") : enabled ? L("Disable", "停用", "Désactiver") : L("Enable", "启用", "Activer"),
            L("Pinyin settings", "拼音设置", "Réglages Pinyin"),
            L("Back", "返回", "Retour")
        };
        int choice = menu(app, L("System Pinyin", "系统拼音", "Pinyin système"), items, 4, selected);
        if (choice < 0 || choice == 3) return;
        selected = (unsigned)choice;
        if (choice == 0) {
            if (issue) { nconfig_error(issue); continue; }
            message(enabled ?
                L("System Pinyin is enabled and remains available after leaving nConfig.", "系统拼音已启用，退出 nConfig 后仍可使用。", "Le Pinyin système est activé et reste disponible après la fermeture de nConfig.") :
                L("System Pinyin is disabled.", "系统拼音已停用。", "Le Pinyin système est désactivé."));
        } else if (choice == 1) {
            if (issue) { nconfig_error(issue); continue; }
            const char *error;
            if (!ime_set_enabled(!enabled, &error)) nconfig_error(error);
        } else if (choice == 2) {
            ime_settings();
        }
    }
}

static void input_page(App *app, const char *heading) {
    const char *items[] = {
        L("System Pinyin", "系统拼音", "Pinyin système"),
        L("Personal phrases", "个人词库", "Expressions personnelles")
    };
    for (;;) {
        int choice = menu(app, heading, items, 2, app->input_row);
        if (choice < 0) return;
        app->input_row = (unsigned)choice;
        if (!choice) ime_page(app);
        else phrases_menu();
    }
}

static int switch_menu(App *app, const char *heading, bool enabled, unsigned selected) {
    const char *items[] = {
        enabled ? L("Status: On", "状态：开启", "État : actif") :
                  L("Status: Off", "状态：关闭", "État : inactif"),
        enabled ? L("Turn off", "关闭", "Désactiver") : L("Turn on", "开启", "Activer"),
        L("Back", "返回", "Retour")
    };
    return menu(app, heading, items, 3, selected);
}

static void save_page(App *app, const char *heading) {
    unsigned selected = 0;
    for (;;) {
        bool enabled = save_enabled();
        int choice = switch_menu(app, heading, enabled, selected);
        if (choice < 0 || choice == 2) return;
        selected = (unsigned)choice;
        if (choice == 0) {
            if (save_issue()) nconfig_error(save_issue());
            else message(enabled ?
                L("Closing a modified native TI document discards unsaved changes without asking. This remains active after leaving nConfig.",
                  "关闭已修改的 TI 系统文档时，将不经询问丢弃未保存的修改。退出 nConfig 后仍生效。",
                  "Fermer un document TI modifié abandonne les changements sans demander. Ce réglage reste actif après la fermeture de nConfig.") :
                L("Native TI documents keep their normal save confirmation. nEdit and nHex save behavior is unchanged.",
                  "TI 系统文档保留正常的保存确认。nEdit 和 nHex 的保存行为不受影响。",
                  "Les documents TI conservent leur confirmation normale. L’enregistrement dans nEdit et nHex ne change pas."));
        } else {
            if (!enabled && !confirm(
                L("Warning: closing a modified native TI document (including Ctrl+W) will immediately discard ALL unsaved changes without asking. This does not save your document. Enable this behavior?",
                  "警告：关闭已修改的 TI 系统文档（包括 Ctrl+W）将立即丢弃全部未保存的修改，不再询问。这不会保存文档。确定启用？",
                  "Attention : fermer un document TI modifié (y compris Ctrl+W) abandonnera immédiatement TOUS les changements non enregistrés, sans demander. Le document ne sera pas enregistré. Activer ?"),
                L("Discard without asking", "不询问并丢弃", "Abandonner sans demander"))) continue;
            const char *error;
            if (!save_set_enabled(!enabled, &error)) nconfig_error(error);
        }
    }
}

static void switch_page(App *app, const char *heading, bool (*enabled)(void),
                        bool (*set_enabled)(bool, const char **), const char *(*issue)(void),
                        const char *description) {
    unsigned selected = 0;
    for (;;) {
        bool on = enabled();
        int choice = switch_menu(app, heading, on, selected);
        if (choice < 0 || choice == 2) return;
        selected = (unsigned)choice;
        if (choice == 0) {
            const char *error = issue ? issue() : NULL;
            if (error) nconfig_error(error);
            else message(description);
        } else {
            const char *error;
            if (!set_enabled(!on, &error)) nconfig_error(error);
        }
    }
}

static void tweaks_page(App *app, const char *heading) {
    const char *items[] = {
        L("Skip save confirmation", "跳过保存确认", "Ignorer la confirmation"),
        L("Power off in Home settings", "首页设置中的“关机”", "Éteindre dans les réglages"),
        L("Home quick launcher", "首页快捷启动器", "Lanceur rapide de l’accueil"),
        L("My Documents enhancements", "我的文档增强", "Outils de Mes classeurs")
    };
    for (;;) {
        int choice = menu(app, heading, items, 4, app->tweaks_row);
        if (choice < 0) return;
        app->tweaks_row = (unsigned)choice;
        if (choice == 0) save_page(app, items[choice]);
        else if (choice == 1) switch_page(app, items[choice], power_enabled, power_set_enabled, power_issue,
            L("Home > Settings > Power off enters system hibernation. With persistent Ndless, save documents first.",
              "首页 > 设置 > 关机进入系统休眠关机。使用持久化 Ndless 时，请先保存文档。",
              "Accueil > Réglages > Éteindre met en veille prolongée. Enregistrez d'abord avec Ndless persistant."));
        else if (choice == 2) switch_page(app, items[choice], launcher_enabled, launcher_set_enabled, NULL,
            L("Adds the quick launcher to Home > Settings. Open favorite programs or recent and pinned files. Press Menu to manage the selected item.",
              "在首页 > 设置中添加快捷启动器，可打开常用程序、最近打开和固定的文件。按 Menu 管理选中项。",
              "Ajoute le lanceur rapide à Accueil > Réglages. Ouvrez vos programmes favoris ou les fichiers récents et épinglés. Menu permet de gérer la sélection."));
        else switch_page(app, items[choice], documents_enabled, documents_set_enabled, NULL,
            L("My Documents shows full extensions and lets you open, rename or delete non-.tns files. Press Menu or Doc for file tools, or Ctrl+Enter to choose a program just once.",
              "“我的文档”显示真实扩展名，可打开、重命名或删除非 .tns 文件。按 Menu 或 Doc 使用文件工具，按 Ctrl+Enter 临时选择打开程序。",
              "Mes classeurs affiche les extensions complètes et permet d’ouvrir, renommer ou supprimer les fichiers hors .tns. Menu ou Doc donne accès aux outils. Ctrl+Enter choisit le programme pour cette ouverture."));
    }
}

static const char *const help[][3] = {
    {"Up/Down\tSelect item", "上下\t选择菜单项", "Haut/Bas\tSélectionner"},
    {"Enter/Click\tOpen / confirm", "Enter/点按\t打开/确认", "Entrée/clic\tOuvrir / valider"},
    {"1-9\tSelect item", "1-9\t选择菜单项", "1-9\tSélectionner"},
    {"Esc\tBack / exit at home", "Esc\t返回上级/主页退出", "Échap\tRetour / quitter l'accueil"},
    {"Associations\tSet open-with", "文件关联\t设置打开程序", "Associations\tProgramme d'ouverture"},
    {"Configuration\tEdit keys / values", "全部配置\t编辑键/值", "Configuration\tModifier clés/valeurs"},
    {"Config file\tChoose configuration", "选择配置文件\t切换配置", "Fichier config.\tChoisir le fichier"},
    {"Startup\tAdd / disable / restore", "启动项\t添加/停用/恢复", "Démarrage\tAjouter / désactiver / rétablir"},
    {"Startup\tMove out / delete", "启动项\t移出/删除", "Démarrage\tDéplacer / supprimer"},
    {"System tweaks\tSwitches save at once", "系统微调\t切换后自动保存", "Réglages système\tSauvegarde immédiate"},
    {"Skip save prompt\tDiscard on close", "跳过保存确认\t关闭时丢弃修改", "Sans confirmation\tFermer et abandonner"},
    {"Home settings\tPower off / hibernate", "首页设置\t关机/立即休眠", "Réglages d'accueil\tÉteindre / hiberner"},
    {"Persistent Ndless\tSave before off", "持久化 Ndless\t关机前保存文档", "Ndless persistant\tEnregistrer avant arrêt"},
    {"ndless/startup\tEnable at boot", "ndless/startup\t开机启用", "ndless/startup\tActiver au démarrage"},
    {"Home settings\tQuick launcher", "首页设置\t快捷启动器", "Réglages d'accueil\tLanceur rapide"},
    {"Quick launcher\tAdd a .tns program", "快捷启动器\t添加 .tns 程序", "Lanceur rapide\tAjouter un programme .tns"},
    {"Enter\tLaunch program", "Enter\t启动程序", "Entrée\tLancer le programme"},
    {"Menu\tMove / remove favorite", "Menu\t排序/移除常用程序", "Menu\tDéplacer / retirer un favori"},
    {"My Documents\tFull extensions", "我的文档增强\t显示真实扩展名", "Mes classeurs\tExtensions complètes"},
    {"Non-.tns files\tOpen / rename / delete", "非 .tns 文件\t打开/改名/删除", "Fichiers hors .tns\tOuvrir / renommer / effacer"},
    {"Menu / Doc\tFile tools", "Menu / Doc\t文件工具", "Menu / Doc\tOutils de fichiers"},
    {"Ctrl+Enter\tOpen with (once)", "Ctrl+Enter\t临时选择打开方式", "Ctrl+Enter\tOuvrir avec (une fois)"},
    {"Search\tName / extension", "文件搜索\t名称/扩展名", "Recherche\tNom / extension"},
    {"Properties\tPath / size / type", "文件属性\t路径/大小/类型", "Propriétés\tChemin / taille / type"},
    {"New file\tText / binary", "新建文件\t文本/二进制", "Nouveau fichier\tTexte / binaire"},
    {"Recent & pinned\tNon-.tns files", "最近与固定\t非 .tns 文件", "Récents et épinglés\tFichiers hors .tns"},
    {"Menu\tPin / unpin a file", "Menu\t固定/取消固定", "Menu\tÉpingler / détacher"},
    {"System Pinyin\tEnable / disable", "系统拼音\t开启/关闭", "Pinyin système\tActiver / désactiver"},
    {"Flag\tChinese / English", "Flag\t切换中英文", "Flag\tChinois / anglais"},
    {"Pinyin\tAbbreviations / fuzzy pairs", "拼音设置\t简拼/模糊音", "Pinyin\tAbréviations / sons proches"},
    {"Left/Right\tCandidate pages", "左右\t候选翻页", "Gauche/Droite\tPages de candidats"},
    {"1-5/Space/Enter\tSelect candidate", "1-5/Space/Enter\t选字", "1-5/Espace/Entrée\tChoisir un candidat"},
    {"Personal phrases\tPinyin + phrase", "个人词库\t添加拼音和短语", "Expressions perso.\tPinyin + expression"},
    {"Enter on phrase\tMove to top / delete", "选中短语按 Enter\t置顶/删除", "Entrée sur un mot\tPlacer en tête / supprimer"},
    {"System / nEdit\tShared phrases", "系统拼音与 nEdit\t共享个人词库", "Système / nEdit\tExpressions partagées"},
    {"Personal phrases\tFirst in candidates", "个人词库\t同码优先显示", "Expressions perso.\tProposées en premier"},
    {"Shared clipboard\tEnable system Pinyin", "跨程序剪贴板\t先开启系统拼音", "Presse-papiers\tActiver le Pinyin système"},
    {"nEdit selection\tCtrl+Shift+C or Menu", "nEdit 选中文字\tCtrl+Shift+C 或 Menu", "Sélection nEdit\tCtrl+Shift+C ou Menu"},
    {"System text field\tCtrl+Shift+V to preview", "系统输入框\tCtrl+Shift+V 预览", "Champ système\tCtrl+Shift+V : aperçu"},
    {"Chinese mode\tvv then Flag to preview", "中文模式\t输入 vv 再按 Flag 预览", "Mode chinois\tvv puis Flag : aperçu"},
    {"Enter / Esc\tPaste / cancel", "Enter / Esc\t粘贴/取消", "Entrée / Échap\tColler / annuler"},
    {"Del\tClear clipboard", "Del\t清空剪贴板", "Suppr\tVider le presse-papiers"},
    {"Personal phrases\tAdd nEdit selection", "个人词库\t添加 nEdit 选区", "Expressions perso.\tAjouter la sélection nEdit"},
    {"Pinyin + Tab\tSave phrase", "填写拼音按 Tab\t保存短语", "Pinyin + Tab\tEnregistrer l’expression"},
    {"Pinyin off / reboot\tClears clipboard", "停用拼音或重启\t清空剪贴板", "Arrêt Pinyin / OS\tVide le presse-papiers"},
};

int nconfig_run(const char *self) {
    App *app = calloc(1, sizeof(*app));
    if (!app) return 1;
    if (!startup_init(&app->startup, config_documents(get_documents_dir()), self)) {
        nconfig_error(app->startup.error);
        free(app);
        return 1;
    }
    if (!ui_canvas_open(&app->canvas)) { free(app); return 1; }
    choose_config(app);
    const char *items[] = {
        L("Ndless configuration", "Ndless 配置", "Configuration Ndless"),
        L("Startup", "启动项", "Démarrage"),
        L("System tweaks", "系统微调", "Réglages système"),
        L("Input methods", "输入法", "Méthodes de saisie"),
        L("Help", "帮助", "Aide"), L("About", "关于", "À propos"), L("Exit", "退出", "Quitter")
    };
    unsigned selected = 0;
    for (;;) {
        int choice = menu(app, title, items, sizeof(items) / sizeof(*items), selected);
        if (choice < 0 || choice == 6) break;
        selected = (unsigned)choice;
        if (choice == 0) ndless_page(app, items[choice]);
        else if (choice == 1) startup_page(app, items[choice]);
        else if (choice == 2) tweaks_page(app, items[choice]);
        else if (choice == 3) input_page(app, items[choice]);
        else ui_information(title,
            L("Ndless, system tweaks and input methods.",
              "Ndless 配置、系统微调与输入法。",
              "Ndless, réglages système et saisie."),
            help, sizeof(help) / sizeof(*help), "GPL-3.0-or-later", choice == 5);
        wait_no_key_pressed();
    }
    config_free(&app->config);
    ui_canvas_close(&app->canvas);
    free(app);
    return 0;
}
