#include "ui.h"
#include "files.h"
#include "ime.h"
#include "save.h"
#include "power.h"
#include "battery.h"
#include "drag.h"
#include "touch_rate.h"
#include "recent.h"
#include "documents.h"
#include "quick.h"
#include "phrases.h"
#include "monitor.h"
#include "autosave.h"
#include "sleep.h"
#include "listing.h"
#include "recycle.h"
#include "../../common/ui.h"
#include "../../common/repeat.h"
#include "../../common/browser.h"
#include "../../common/error.h"
#include "../../common/config_path.h"

#include <libndls.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define L(en, zh, fr) ui_text(en, zh, fr)

static const char title[] = "nConfig";

typedef struct {
    UiCanvas canvas;
    unsigned tweaks_row, input_row;
} App;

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
        {"Invalid setting: ", "设置值无效：", "Valeur incorrecte : "},
        {"Save confirmation switch requires CX II OS 6.4.0.74", "保存确认开关需要 CX II OS 6.4.0.74", "Ce réglage nécessite CX II OS 6.4.0.74"},
        {"Save confirmation hook changed during installation", "安装时保存确认钩子发生变化", "Le point d’entrée de confirmation a changé pendant l’installation"},
        {"Save confirmation hook conflict; restart calculator", "保存确认钩子冲突，请重启计算器", "Conflit de confirmation ; redémarrez la calculatrice"},
        {"Save switch was not saved; could not restore confirmation", "开关未保存，且无法恢复保存确认", "Réglage non enregistré ; impossible de rétablir la confirmation"},
        {"Confirmation restored for this session; settings were not saved", "本次会话已恢复保存确认，但设置未保存", "Confirmation rétablie pour cette session ; réglage non enregistré"},
        {"Power off menu was not saved; could not restore the previous menu", "关机菜单设置未保存，且无法恢复原菜单", "Réglage non enregistré ; impossible de rétablir le menu précédent"},
        {"Power off menu removed for this session; settings were not saved", "本次会话已移除关机菜单，但设置未保存", "Entrée retirée pour cette session ; réglage non enregistré"},
        {"Native power off unavailable", "系统关机接口不可用", "Arrêt natif indisponible"},
        {"Battery tooltip unsupported", "此系统不支持电池详细提示", "Infobulle de batterie non prise en charge"},
        {"Battery tooltip changed; restart calculator", "电池提示已更改，请重启计算器", "Infobulle de batterie modifiée ; redémarrez la calculatrice"},
        {"Click drag unsupported", "此系统不支持按住拖动", "Glisser avec le clic non pris en charge"},
        {"Touchpad report rate unsupported", "此系统不支持调整触摸板回报率", "Fréquence du pavé tactile non réglable"},
        {"Recent programs unsupported", "此系统不支持最近使用的程序", "Programmes récents non pris en charge"},
        {"Recent programs changed; restart calculator", "最近程序列表已更改，请重启计算器", "Programmes récents modifiés ; redémarrez la calculatrice"},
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
        {"Pinyin settings rejected; could not restore saved settings", "拼音设置未生效，且无法恢复已保存的设置", "Réglages Pinyin refusés ; impossible de rétablir les réglages enregistrés"},
        {"Pinyin settings were not saved", "拼音设置未保存", "Les réglages Pinyin n’ont pas été enregistrés"},
        {"path is too long", "路径过长", "chemin trop long"},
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
        {"Destination exists", "目标已存在", "La destination existe"},
        {"Invalid documents path", "文档根路径无效", "Chemin des documents invalide"},
        {"Protected path", "受保护路径", "Chemin protégé"},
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

static int menu(App *app, const char *heading, const char *const *items, unsigned count, unsigned selected) {
    int choice = ui_menu(&app->canvas, heading, items, count, selected);
    wait_no_key_pressed();
    return choice;
}

static int file_menu(UiCanvas *canvas, const char *path, const FileList *list,
                     unsigned *selected, char *focus) {
    size_t total = list->count, top = 0;
    if (focus[0]) {
        *selected = 0;
        for (size_t i = 0; i < total; ++i)
            if (!strcmp(list->items[i].name, focus)) { *selected = i; break; }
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
        ui_draw_header(canvas->gc, &ui_themes[0], title);
        ui_draw_row_text(canvas->gc, path, 8, UI_LIST_Y, 304, Regular9, ui_themes[0].muted);
        for (size_t row = 0; row < UI_VISIBLE_ROWS - 1 && top + row < total; ++row) {
            size_t index = top + row;
            int y = UI_LIST_Y + UI_ROW_HEIGHT * (int)(row + 1);
            const FileItem *item = &list->items[index];
            ui_draw_file_row(canvas->gc, &ui_themes[0], y, item->name,
                             item->is_directory, index == *selected);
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

static bool browse(UiCanvas *canvas, const char *root, char *output) {
    char directory[FILENAME_MAX], focus[FILENAME_MAX] = "";
    if (!root || !browser_initial_directory(directory, sizeof(directory), root, root)) {
        nconfig_error("cannot read directory");
        return false;
    }
    unsigned selected = 0;
    for (;;) {
        FileList list;
        if (!files_list(directory, &list)) { nconfig_error("cannot read directory"); return false; }
        size_t kept = 0;
        for (size_t i = 0; i < list.count; ++i) {
            char path[FILENAME_MAX];
            if (browser_join_path(path, sizeof(path), directory, list.items[i].name) && listing_hidden(path))
                free(list.items[i].name);
            else list.items[kept++] = list.items[i];
        }
        list.count = kept;
        int choice = file_menu(canvas, directory, &list, &selected, focus);
        if (choice < 0) {
            files_free(&list);
            if (!strcmp(directory, root)) return false;
            const char *name = strrchr(directory, '/');
            strcpy(focus, name ? name + 1 : directory);
            browser_parent_directory(directory, root);
            continue;
        }
        const FileItem *item = &list.items[choice];
        char path[FILENAME_MAX];
        bool folder = item->is_directory;
        bool ok = browser_join_path(path, sizeof(path), directory, item->name);
        files_free(&list);
        if (!ok) nconfig_error("path is too long");
        else if (folder) { strcpy(directory, path); selected = 0; }
        else { strcpy(output, path); return true; }
    }
}

bool nconfig_pick_in(const char *folder, char *path) {
    if (folder && listing_hidden(folder)) {
        message(L("Folder hidden. Change visibility in File > View and sorting.", "文件夹已隐藏。请在文件 > 显示与排序中更改可见性。", "Dossier masqué. Vérifiez Fichier > Affichage et tri."));
        return false;
    }
    UiCanvas canvas;
    if (!ui_canvas_open(&canvas)) {
        message(L("Cannot open file picker.", "无法打开文件选择器。", "Impossible d’ouvrir le sélecteur de fichiers."));
        return false;
    }
    bool picked = browse(&canvas, folder ? folder : config_documents(get_documents_dir()), path);
    ui_canvas_close(&canvas);
    return picked;
}

bool nconfig_pick_file(char *path) {
    return nconfig_pick_in(NULL, path);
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
        L("Personal phrases", "个人词库", "Expressions personnelles"),
        L("Vocabulary", "词库管理", "Vocabulaire"),
        L("System clipboard & history", "系统剪贴板与历史", "Presse-papiers et historique")
    };
    for (;;) {
        int choice = menu(app, heading, items, 4, app->input_row);
        if (choice < 0) return;
        app->input_row = (unsigned)choice;
        if (!choice) ime_page(app);
        else if (choice == 1) phrases_menu();
        else if (choice == 2) vocabulary_page(&app->canvas);
        else {
            PinyinOptions options = *ime_options();
            int share = options.clipboard;
            UiField fields[] = {
                {.type = UI_FIELD_CHECK, .label = items[choice], .value = &share},
                {.type = UI_FIELD_LABEL, .label = L("Requires System Pinyin", "需开启系统拼音", "Activer le Pinyin système")},
                {.type = UI_FIELD_LABEL, .label = L("Ctrl+Shift+V: text history", "Ctrl+Shift+V：文本历史", "Ctrl+Maj+V : historique")}
            };
            if (!ui_form(items[choice], fields, 3)) continue;
            options.clipboard = share != 0;
            const char *error;
            if (!ime_set_options(options, &error)) nconfig_error(error);
        }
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
            if (!enabled && !nconfig_confirm(title,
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

static bool punctuation_enabled(void) {
    return ime_options()->punctuation;
}

static bool set_punctuation(bool enabled, const char **error) {
    PinyinOptions options = *ime_options();
    options.punctuation = enabled;
    return ime_set_options(options, error);
}

static void tweaks_page(App *app, const char *heading) {
    const char *items[] = {
        L("Skip save confirmation", "跳过保存确认", "Ignorer la confirmation"),
        L("Power off in Home settings", "首页设置中的“关机”", "Éteindre dans les réglages"),
        L("Home quick launcher", "首页快捷启动器", "Lanceur rapide de l’accueil"),
        L("My Documents enhancements", "我的文档增强", "Outils de Mes classeurs"),
        L("Detailed battery tooltip", "电池详细提示", "Infobulle de batterie détaillée"),
        L("Hold Click to drag", "按住触摸板拖动", "Glisser avec le clic"),
        L("Programs in Home > Recent", "首页“最近”显示程序", "Programmes récents à l’accueil"),
        L("Bilingual ?! key", "中英文标点键 ?!", "Touche ?! bilingue"),
        L("Naming and autosave", "自动命名与保存", "Noms et enregistrement"),
        L("Battery monitor", "电池监视器", "Moniteur de batterie"),
        L("Standby and hibernation", "待机与休眠时间", "Veille et veille prolongée"),
        L("My Documents: view and sorting", "我的文档：显示与排序", "Mes classeurs : affichage et tri"),
        L("My Documents: recycle bin", "我的文档：回收站", "Mes classeurs : corbeille"),
        L("Higher touchpad report rate", "增加触摸板回报率", "Pavé tactile : fréquence accrue")
    };
    for (;;) {
        int choice = menu(app, heading, items, sizeof(items) / sizeof(items[0]), app->tweaks_row);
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
        else if (choice == 3) switch_page(app, items[choice], documents_enabled, documents_set_enabled, NULL,
            L("In My Documents, open, rename or delete non-.tns files. Menu or Doc > File: search, favorites, visibility, sorting and recycle bin. Ctrl+Enter selects a program.",
              "在“我的文档”中可打开、重命名或删除非 .tns 文件。按 Menu 或 Doc，进入“文件”使用搜索、收藏、隐藏、排序和回收站。按 Ctrl+Enter 选择打开程序。",
              "Mes classeurs : ouvrez, renommez ou supprimez les fichiers hors .tns. Menu ou Doc > Fichier : recherche, favoris, visibilité, tri et corbeille. Ctrl+Entrée choisit le programme."));
        else if (choice == 4) switch_page(app, items[choice], battery_enabled, battery_set_enabled, NULL,
            L("Hover to see battery and USB voltages. Charge level is estimated from average voltage. Enable the battery monitor to see the trend while plugged in.",
              "悬停查看电池和 USB 电压。电量按平均电压估算，接电时仅供参考。开启电池监视器可查看接电后的电压趋势。",
              "Survolez la batterie pour voir les tensions de la batterie et du port USB. Le niveau est estimé selon la tension moyenne. Activez le suivi pour voir la tendance sur secteur."));
        else if (choice == 5) switch_page(app, items[choice], drag_enabled, drag_set_enabled, NULL,
            L("Hold the center of the touchpad and slide to drag. Release to drop.",
              "按住触摸板中央并滑动即可拖动，松手结束。",
              "Maintenez le centre du pavé tactile enfoncé et glissez. Relâchez pour déposer."));
        else if (choice == 6) switch_page(app, items[choice], recent_enabled, recent_set_enabled, NULL,
            L("Ndless programs opened from My Documents share the five Home > Recent slots with documents. Turn off to remove these programs from the list.",
              "从“我的文档”打开的 Ndless 程序和普通文档共用首页“最近”的五个位置。关闭后移除这些程序记录。",
              "Les programmes Ndless ouverts dans Mes classeurs partagent les cinq places de Récents avec les documents. Désactivez pour retirer ces programmes."));
        else if (choice == 8) autosave_page(&app->canvas);
        else if (choice == 9) battery_page(&app->canvas);
        else if (choice == 10) sleep_page(&app->canvas);
        else if (choice == 11) listing_page(&app->canvas);
        else if (choice == 12) recycle_page(&app->canvas);
        else if (choice == 13) switch_page(app, items[choice], touch_rate_enabled, touch_rate_set_enabled, NULL,
            L("Halves the interval between pointer updates during continuous motion. Click and hold timing stays the same.",
              "连续滑动时，系统上报指针移动的间隔减半。点击和长按的判定时间保持不变。",
              "Pendant le glissement, le délai entre deux mises à jour du pointeur est divisé par deux. Les délais du clic et de l’appui long restent identiques."));
        else switch_page(app, items[choice], punctuation_enabled, set_punctuation, NULL,
            L("With System Pinyin enabled, ?! shows punctuation for the current input language. Flag switches between Chinese and English.",
              "启用系统拼音后，?! 按当前输入语言显示标点。按 Flag 切换中英文。",
              "Avec le Pinyin système, ?! affiche la ponctuation de la langue de saisie. Flag alterne entre chinois et anglais."));
    }
}

static const char *const help[][3] = {
    {"Up/Down\tSelect item", "上下\t选择菜单项", "Haut/Bas\tSélectionner"},
    {"Enter/Click\tOpen / confirm", "Enter/点按\t打开/确认", "Entrée/clic\tOuvrir / valider"},
    {"1-9\tSelect item", "1-9\t选择菜单项", "1-9\tSélectionner"},
    {"Esc\tBack / exit at home", "Esc\t返回上级/主页退出", "Échap\tRetour / quitter l'accueil"},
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
    {"Menu / Doc\tFile", "Menu / Doc\t文件", "Menu / Doc\tFichier"},
    {"Ctrl+Enter\tOpen with", "Ctrl+Enter\t选择打开方式", "Ctrl+Entrée\tOuvrir avec"},
    {"File\tFavorites / hidden items", "文件\t收藏目录/隐藏项目", "Fichier\tFavoris / éléments masqués"},
    {"Recycle bin\tDel moves one item", "回收站\tDel 移入单项", "Corbeille\tSuppr déplace un élément"},
    {"Autosave\tNamed documents only", "自动保存\t仅已命名的文档", "Enregistrement auto\tClasseurs nommés"},
    {"Startup timing\tLater items only", "启动耗时\t仅统计后续启动项", "Chronométrage\tÉléments suivants"},
    {"Search\tName / extension", "文件搜索\t名称/扩展名", "Recherche\tNom / extension"},
    {"Properties\tPath / size / type", "文件属性\t路径/大小/类型", "Propriétés\tChemin / taille / type"},
    {"New file\tText / binary", "新建文件\t文本/二进制", "Nouveau fichier\tTexte / binaire"},
    {"Recent & pinned\tNon-.tns files", "最近与固定\t非 .tns 文件", "Récents et épinglés\tFichiers hors .tns"},
    {"Menu\tPin / unpin a file", "Menu\t固定/取消固定", "Menu\tÉpingler / détacher"},
    {"Battery icon\tVoltage / estimate", "电池图标\t电压/电量估算", "Batterie\tTension / estimation"},
    {"Hold Click\tSlide to drag", "按住触摸板中央\t滑动拖拽", "Clic maintenu\tGlisser"},
    {"Touchpad rate\tFaster pointer updates", "触摸板回报率\t加快指针更新", "Pavé tactile\tSuivi plus fréquent"},
    {"Home > Recent\tReopen programs", "首页 > 最近\t重新打开程序", "Accueil > Récents\tRelancer un programme"},
    {"System Pinyin\tEnable / disable", "系统拼音\t开启/关闭", "Pinyin système\tActiver / désactiver"},
    {"Flag\tChinese / English", "Flag\t切换中英文", "Flag\tChinois / anglais"},
    {"?!\tInput language symbols", "?!\t中英文标点", "?!\tPonctuation bilingue"},
    {"Shift+Space\tFull / half width", "Shift+空格\t切换全角/半角", "Maj+Espace\tPleine / demi-chasse"},
    {"Continuous Pinyin\tPick words in order", "连续拼音\t分段选词", "Pinyin continu\tChoisir mot par mot"},
    {"Local learning\tRemember choices", "本地学习\t记住选词和组合词", "Apprentissage local\tMémoriser les choix"},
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
    {"Del / Ctrl+Del\tDelete / clear history", "Del / Ctrl+Del\t删除/清空历史", "Suppr / Ctrl+Suppr\tRetirer / tout effacer"},
    {"Personal phrases\tAdd nEdit selection", "个人词库\t添加 nEdit 选区", "Expressions perso.\tAjouter la sélection nEdit"},
    {"Pinyin + Tab\tSave phrase", "填写拼音按 Tab\t保存短语", "Pinyin + Tab\tEnregistrer l’expression"},
    {"Pinyin off / reboot\tClears clipboard", "停用拼音或重启\t清空剪贴板", "Arrêt Pinyin / OS\tVide le presse-papiers"},
};

int nconfig_run(void) {
    App app = {0};
    if (!ui_canvas_open(&app.canvas)) return 1;
    const char *items[] = {
        L("System tweaks", "系统微调", "Réglages système"),
        L("Input methods", "输入法", "Méthodes de saisie"),
        L("Startup timing", "启动耗时统计", "Durée du démarrage"),
        L("Resident modules", "驻留模块管理", "Modules résidents"),
        L("Help", "帮助", "Aide"), L("About", "关于", "À propos"), L("Exit", "退出", "Quitter")
    };
    unsigned selected = 0;
    for (;;) {
        int choice = menu(&app, title, items, sizeof(items) / sizeof(*items), selected);
        if (choice < 0 || choice == 6) break;
        selected = (unsigned)choice;
        if (choice == 0) tweaks_page(&app, items[choice]);
        else if (choice == 1) input_page(&app, items[choice]);
        else if (choice == 2) monitor_page(&app.canvas);
        else if (choice == 3) resident_page(&app.canvas);
        else ui_information(title,
            L("System tweaks and input methods.",
              "系统微调与输入法。",
              "Réglages système et saisie."),
            help, sizeof(help) / sizeof(*help), "GPL-3.0-or-later", choice == 5);
        wait_no_key_pressed();
    }
    ui_canvas_close(&app.canvas);
    return 0;
}
