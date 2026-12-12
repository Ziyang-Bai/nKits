#include "platform.h"
#include "ui.h"
#include "resident.h"
#include "resident_build.h"
#include "version.h"
#include "common/ui.h"
#include "common/information.h"
#include "common/browser.h"
#include "common/config_path.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define ORIGINAL_PATH "/documents/themeeditor.original"
#define FILE_LIMIT 65536
#define L(en, zh, fr) ui_text(en, zh, fr)

static struct {
    Theme theme;
    ThemePlatform platform;
    uint32_t original[THEME_MAX_ITEMS][2];
    char path[256], program[128], config[FILENAME_MAX];
    unsigned index, mode, column;
    uint32_t seed;
    void (*menu_action)(void *, unsigned, unsigned);
    uint16_t *screen;
    bool patch, foreground, request, ready, dirty, removed, redraw;
} storage, *app;
static bool native, quiet, native_shifted;
static unsigned native_held, native_pressed, native_hex_held;
static int native_hex_pressed = -1;
static char file_data[FILE_LIMIT];
static const char title[] = "ThemeEditor";

static const char *const help[][3] = {
    {"Edit colors\tOpen selected interface", "编辑配色\t打开所选界面", "Modifier\tOuvrir l'interface choisie"},
    {"Arrows (list)\tSelect color", "方向键（列表）\t选择颜色", "Flèches (liste)\tChoisir une couleur"},
    {"Enter (list)\tEdit RGB", "Enter（列表）\t编辑 RGB", "Entrée (liste)\tModifier RGB"},
    {"Left/Right\tSelect RGB channel", "左右\t选择 RGB 通道", "Gauche/Droite\tChoisir le canal RGB"},
    {"Up/Down\tAdjust channel", "上下\t调节通道值", "Haut/Bas\tAjuster le canal"},
    {"Shift+Up/Down\tAdjust by 10", "Shift+上下\t步进 10", "Maj+Haut/Bas\tAjuster par pas de 10"},
    {"0-9/A-F\tEnter hex value", "0-9/A-F\t输入十六进制", "0-9/A-F\tSaisir en hexadécimal"},
    {"Enter (RGB)\tApply value", "Enter（RGB）\t应用数值", "Entrée (RGB)\tAppliquer la valeur"},
    {"I/R\tInvert / randomize", "I/R\t反色/随机", "I/R\tInverser / aléatoire"},
    {"Tab\tChange color column", "Tab\t切换配色列", "Tab\tChanger de colonne"},
    {"Menu\tColor / file actions", "Menu\t配色/文件操作", "Menu\tActions couleurs / fichiers"},
    {"Live mode\tNative RGB dialogs", "实时模式\t系统 RGB 对话框", "Mode direct\tDialogues RGB natifs"},
    {"Files\tOpen / save / new theme", "文件\t打开/保存/新建主题", "Fichiers\tOuvrir / sauver / créer"},
    {"Exit\tSave; keep colors active", "退出\t保存并保留当前配色", "Quitter\tEnregistrer ; garder les couleurs"},
    {"Options\tRestore / uninstall", "选项\t恢复原配色/卸载", "Options\tRétablir / désinstaller"},
    {"Original\tLevak, 2013", "原版作者\tLevak，2013", "Original\tLevak, 2013"}
};

static int native_menu(const char *subtitle, const char *const *items, unsigned count, int initial);
static void information(bool about);
static void home(void);

static void clear_native_input(void) {
    native_held = native_pressed = native_hex_held = 0;
    native_hex_pressed = -1;
    native_shifted = false;
}

static bool numeric(const char *subtitle, const char *label, int *value, int low, int high) {
    if (!native) {
        int next = *value;
        UiField field = {.label = label, .type = UI_FIELD_NUMBER,
            .value = &next, .min = low, .max = high, .step = 1};
        if (!ui_form(subtitle, &field, 1)) return false;
        *value = next;
        return true;
    }
    uint16_t t[32], s[192], l[256];
    ui_utf8_to_u16(title, t, 32); ui_utf8_to_u16(subtitle, s, 192); ui_utf8_to_u16(label, l, 256);
    int (*dialog)(int, const uint16_t *, const uint16_t *, const uint16_t *, int *, int, int, int) =
        resident_native(e__show_1NumericInput);
    unsigned mask = resident_lock();
    resident_unlock(mask & ~0xc0u);
    int result = dialog(0, t, s, l, value, 1, low <= 0 ? -2 : low, high);
    resident_unlock(mask);
    clear_native_input();
    if (*value < low) *value = low;
    return result == 5103;
}

static bool question(const char *message) {
    const char *yes_text = L("Yes", "是", "Oui"), *no_text = L("No", "否", "Non");
    if (!native) return ui_confirm(title, message, yes_text, no_text) == 1;
    uint16_t t[32], m[256], yes[8], no[8];
    unsigned actions;
    ui_utf8_to_u16(title, t, 32); ui_utf8_to_u16(message, m, 256);
    ui_utf8_to_u16(yes_text, yes, 8); ui_utf8_to_u16(no_text, no, 8);
    int result = resident_question(t, m, yes, no, &actions);
    clear_native_input();
    return result == 1;
}

static void message(const char *text) {
    if (quiet) return;
    text = ui_error(text);
    if (!native) { ui_message(title, text); return; }
    uint16_t t[32], m[384], ok[16], back[16];
    unsigned actions;
    ui_utf8_to_u16(title, t, 32); ui_utf8_to_u16(text, m, 384);
    ui_utf8_to_u16(L("OK", "确定", "OK"), ok, 16); ui_utf8_to_u16(L("Back", "返回", "Retour"), back, 16);
    resident_question(t, m, ok, back, &actions);
    clear_native_input();
}

static int menu(const char *subtitle, const char *const *items, unsigned count, int initial) {
    if (!native) {
        UiCanvas canvas;
        if (!ui_canvas_open(&canvas)) { message(L("Cannot open the menu display.", "无法打开菜单显示界面。", "Impossible d'afficher le menu.")); return -1; }
        int choice = ui_menu(&canvas, subtitle, items, count, initial);
        ui_canvas_close(&canvas);
        return choice;
    }
    return native_menu(subtitle, items, count, initial);
}

static int file_open(const char *path, int flags) {
    return native ? resident_open(path, flags, 0600) : open(path, flags, 0600);
}
static int file_read(int fd, void *data, unsigned size) {
    return native ? resident_read(fd, data, size) : read(fd, data, size);
}
static int file_write(int fd, const void *data, unsigned size) {
    return native ? resident_write(fd, data, size) : write(fd, data, size);
}
static int file_close(int fd) { return native ? resident_close(fd) : close(fd); }
static int file_remove(const char *path) { return native ? resident_remove(path) : remove(path); }
static int file_errno(void) { return native ? resident_errno() : errno; }

static int read_file(const char *path, char *data, unsigned cap) {
    int fd = file_open(path, O_RDONLY), size = 0;
    if (fd < 0) return file_errno() == ENOENT ? -2 : -1;
    while ((unsigned)size < cap) {
        int n = file_read(fd, data + size, cap - (unsigned)size);
        if (n < 0) { size = -1; break; }
        if (!n) break;
        size += n;
    }
    if (size == (int)cap) {
        char extra;
        if (file_read(fd, &extra, 1) != 0) size = -1;
    }
    if (file_close(fd)) size = -1;
    return size;
}

static bool write_all(int fd, const void *data, unsigned size) {
    unsigned used = 0;
    while (used < size) {
        int n = file_write(fd, (const char *)data + used, size - used);
        if (n <= 0) return false;
        used += (unsigned)n;
    }
    return true;
}

static bool copy_file(const char *from, const char *to) {
    char buf[512];
    int in = file_open(from, O_RDONLY);
    if (in < 0) return false;
    int out = file_open(to, O_WRONLY | O_CREAT | O_TRUNC);
    bool ok = out >= 0;
    int n;
    while (ok && (n = file_read(in, buf, sizeof(buf))) != 0) {
        if (n < 0 || !write_all(out, buf, (unsigned)n)) ok = false;
    }
    if (out >= 0 && file_close(out)) ok = false;
    if (file_close(in)) ok = false;
    return ok;
}

static bool equal_file(const char *path, const char *data, unsigned size) {
    char buf[512];
    unsigned used = 0;
    int fd = file_open(path, O_RDONLY);
    if (fd < 0) return false;
    bool ok = true;
    while (ok && used < size) {
        unsigned count = size - used;
        if (count > sizeof(buf)) count = sizeof(buf);
        int n = file_read(fd, buf, count);
        if (n <= 0 || memcmp(data + used, buf, (size_t)n)) ok = false;
        else used += (unsigned)n;
    }
    if (ok && file_read(fd, buf, 1) != 0) ok = false;
    if (file_close(fd)) ok = false;
    return ok;
}

static bool save_file(const char *path, const char *data, unsigned size) {
    char tmp[280], backup[280];
    if (snprintf(tmp, sizeof(tmp), "%s.themeeditor.tmp", path) >= (int)sizeof(tmp) ||
        snprintf(backup, sizeof(backup), "%s.themeeditor.backup", path) >= (int)sizeof(backup)) return false;
    int existing = file_open(backup, O_RDONLY);
    if (existing >= 0) { file_close(existing); return false; }
    if (file_errno() != ENOENT) return false;
    int fd = file_open(tmp, O_WRONLY | O_CREAT | O_TRUNC);
    if (fd < 0) return false;
    bool ok = write_all(fd, data, size);
    if (file_close(fd)) ok = false;
    if (!ok || !equal_file(tmp, data, size)) { file_remove(tmp); return false; }
    existing = file_open(path, O_RDONLY);
    bool had_file = existing >= 0;
    if (had_file) file_close(existing);
    else if (file_errno() != ENOENT) { file_remove(tmp); return false; }
    if (had_file && !copy_file(path, backup)) { file_remove(tmp); return false; }
    if (!copy_file(tmp, path) || !equal_file(path, data, size)) {
        if (had_file) copy_file(backup, path);
        else file_remove(path);
        file_remove(tmp);
        return false;
    }
    file_remove(tmp);
    if (had_file) file_remove(backup);
    return true;
}

static void repaint(void) {
    app->redraw = false;
    if (!native) { refresh_osscr(); return; }
    void (*home)(void) = resident_native(e_refresh_homescr);
    void (*browser)(int) = resident_native(e_refresh_docbrowser);
    home(); browser(0x1b5a);
}

static void apply(void) {
    theme_platform_apply(&app->platform, &app->theme);
    app->dirty = true;
    app->redraw = true;
    if (native) repaint();
}

static bool save_config(void) {
    char data[512];
    int len = snprintf(data, sizeof(data), "nKits ThemeEditor 1\n%s\n%u %u %u %u\n%s\n",
                       app->path[0] ? app->path : "-", app->index, app->mode, app->patch, app->column, app->program[0] ? app->program : "-");
    return len > 0 && len < (int)sizeof(data) && save_file(app->config, data, (unsigned)len);
}

static bool save_theme(void) {
    unsigned used = 0;
    for (unsigned i = 0; i < app->theme.count; ++i) {
        int n = theme_line(&app->theme, i, file_data + used, sizeof(file_data) - used);
        if (n < 0 || (unsigned)n >= sizeof(file_data) - used) return false;
        used += (unsigned)n;
    }
    if (!save_file(app->path, file_data, used)) return false;
    app->dirty = false;
    if (!save_config()) message(L("Theme saved. Could not remember its path or editor settings.", "主题已保存，但无法记住路径或编辑器设置。", "Thème enregistré. Impossible de mémoriser le chemin ou les réglages."));
    return true;
}

static bool load_theme(const char *path) {
    int size = read_file(path, file_data, sizeof(file_data));
    if (size < 0 || !theme_decode(&app->theme, file_data, (size_t)size)) {
        message(L("Cannot open theme: read error, no matching names, or invalid/duplicate RGB entries. Nothing was changed.", "无法打开主题：读取错误、名称不匹配，或 RGB 项无效/重复。未做任何更改。", "Impossible d'ouvrir le thème : lecture, noms ou entrées RGB invalides/dupliquées. Aucun changement."));
        return false;
    }
    if (path != app->path) strcpy(app->path, path);
    theme_platform_apply(&app->platform, &app->theme);
    app->redraw = true;
    app->dirty = false;
    save_config();
    if (native) repaint();
    return true;
}

static bool choose_path(char path[256]) {
    char folder[256] = "/", name[256] = "mytheme.theme";
    unsigned actions;
    int result = resident_save_dialog(folder, name, &actions);
    if (native) clear_native_input();
    if (result != 5103) return false;
    size_t len = strlen(name);
    const char *suffix = len >= 4 && !strcmp(name + len - 4, ".tns") ? "" : ".tns";
    const char *root = !strncmp(folder, "/documents", 10) ? "" : "/documents";
    const char *slash = folder[0] == '/' ? "" : "/";
    const char *join = folder[0] && folder[strlen(folder) - 1] == '/' ? "" : "/";
    int n = snprintf(path, 256, "%s%s%s%s%s%s", root, slash, folder, join, name, suffix);
    if (!name[0] || n < 0 || n >= 256 || strncmp(path, "/documents/", 11)) {
        message(L("Theme path is too long or outside My Documents.", "主题路径过长或不在“我的文档”内。", "Chemin trop long ou hors de Mes documents."));
        return false;
    }
    return true;
}

static void save_as(void) {
    char path[256], old[256];
    if (!choose_path(path)) return;
    int fd = file_open(path, O_RDONLY);
    if (fd >= 0) {
        file_close(fd);
        if (!question(L("Replace this existing theme?", "替换已有主题？", "Remplacer ce thème existant ?"))) return;
    } else if (file_errno() != ENOENT) { message(L("Cannot access destination.", "无法访问目标位置。", "Destination inaccessible.")); return; }
    strcpy(old, app->path);
    strcpy(app->path, path);
    if (!save_theme()) { strcpy(app->path, old); message(L("Save failed. Theme remains in memory; original file or .themeeditor.backup is kept.", "保存失败。主题仍在内存中，原文件或 .themeeditor.backup 已保留。", "Échec de l'enregistrement. Thème en mémoire ; original ou .themeeditor.backup conservé.")); }
}

static void reset_colors(void) {
    if (!question(L("Restore the original OS colors? The current theme file is not overwritten.", "恢复系统原始配色？不会覆盖当前主题文件。", "Rétablir les couleurs d'origine ? Le fichier du thème ne sera pas écrasé."))) return;
    memcpy(app->theme.colors, app->original, sizeof(app->original));
    theme_platform_apply(&app->platform, &app->theme);
    app->dirty = false;
    app->path[0] = 0;
    save_config();
    repaint();
}

static void menu_callback(void *button, unsigned command, unsigned event) {
    (void)button; (void)command;
    if (event == 0x14c0bu || event == 0x14c0du) app->request = true;
}

static bool association_remove(void) {
    static const char path[] = "/documents/ndless/ndless.cfg.tns";
    if (!app->program[0]) return true;
    int size = read_file(path, file_data, sizeof(file_data) - 1);
    if (size == -2) return true;
    if (size < 0) return false;
    file_data[size] = 0;
    char target[160];
    snprintf(target, sizeof(target), "ext.theme=%s", app->program);
    unsigned used = 0;
    for (int at = 0; at < size;) {
        int end = at;
        while (end < size && file_data[end] != '\n') ++end;
        int len = end - at;
        if (len && file_data[at + len - 1] == '\r') --len;
        bool ours = (size_t)len == strlen(target) && !memcmp(file_data + at, target, (size_t)len);
        if (end < size) ++end;
        if (!ours) { memmove(file_data + used, file_data + at, (size_t)(end - at)); used += (unsigned)(end - at); }
        at = end;
    }
    return used == (unsigned)size || save_file(path, file_data, used);
}

static void uninstall(void) {
    const char *error;
    if (!question(L("Restore colors and remove ThemeEditor settings? Theme files are kept. Remove a startup copy yourself.", "恢复配色并移除 ThemeEditor 设置？保留主题文件；请自行移除开机启动副本。", "Rétablir les couleurs et supprimer les réglages ? Thèmes conservés. Retirez vous-même la copie de démarrage."))) return;
    if (!association_remove()) { message(L("Could not remove the theme association. Installation settings were kept.", "无法移除主题关联，已保留安装设置。", "Impossible de retirer l'association. Réglages conservés.")); return; }
    if (!settings_menu(&app->platform.menu, SETTINGS_THEME, false, app->menu_action, &error)) { message(error); return; }
    memcpy(app->theme.colors, app->original, sizeof(app->original));
    theme_platform_apply(&app->platform, &app->theme);
    app->dirty = false;
    app->path[0] = 0;
    app->patch = false;
    app->request = false;
    if ((file_remove(app->config) && file_errno() != ENOENT) ||
        (file_remove(ORIGINAL_PATH) && file_errno() != ENOENT)) {
        message(L("Could not remove settings. Original colors and OS menu were restored.", "无法移除设置。已恢复原始配色和系统菜单。", "Impossible de supprimer les réglages. Couleurs et menu d'origine rétablis."));
        return;
    }
    app->removed = true;
    app->ready = false;
    app->patch = false;
    app->request = false;
    app->dirty = false;
    repaint();
}

static void options(void) {
    const char *const items[] = {L("UI", "界面", "Interface"), L("Entry", "菜单入口", "Entrée"),
        L("Reset", "重置", "Réinitialiser"), L("Uninstall", "卸载", "Désinstaller")};
    int action = 0;
    while (!app->removed) {
        action = menu(L("Options", "选项", "Options"), items, 4, action);
        if (action < 0) break;
        if (action == 0) {
            const char *const modes[] = {L("Both", "列表与实时", "Les deux"), L("Live", "实时", "Direct"), L("List", "列表", "Liste")};
            int mode = menu(L("Interface", "界面", "Interface"), modes, 3, (int)app->mode);
            if (mode >= 0) app->mode = (unsigned)mode;
        } else if (action == 1) {
            const char *error;
            bool enable = question(L("Enable ThemeEditor in Home > Settings? Disable removes only this entry.", "在主页 > 设置中启用 ThemeEditor？选择“否”仅移除此入口。", "Activer ThemeEditor dans Accueil > Réglages ? Non retire uniquement cette entrée."));
            if (settings_menu(&app->platform.menu, SETTINGS_THEME, enable, app->menu_action, &error)) app->patch = enable;
            else message(error);
        } else if (action == 2) reset_colors();
        else if (action == 3) uninstall();
        if (!app->removed) save_config();
    }
}

static void transform(bool random) {
    unsigned first = app->index, count = 1;
    const char *const scopes[] = {L("Selected item", "当前项目", "Élément sélectionné"), L("All items", "全部项目", "Tous les éléments")};
    int scope = menu(L("Apply to", "应用范围", "Appliquer à"), scopes, 2, 0);
    if (scope < 0) return;
    if (scope == 1) { first = 0; count = app->theme.count; }
    if (random) theme_random(&app->theme, first, count, app->column, &app->seed);
    else theme_invert(&app->theme, first, count, app->column);
    apply();
}

static void native_editor(void) {
    const char *const home[] = {L("Colors", "颜色", "Couleurs"), L("Files", "文件", "Fichiers"),
        L("Options", "选项", "Options"), L("Back", "返回", "Retour")};
    const char *const colors[] = {"RGB", L("Item", "项目", "Élément"), L("Invert", "反色", "Inverser"),
        L("Random", "随机", "Aléatoire"), L("Column", "配色列", "Colonne")};
    const char *const files[] = {L("Open", "打开", "Ouvrir"), L("Save", "保存", "Enregistrer"),
        L("Save as", "另存为", "Enregistrer sous"), L("New", "新建", "Nouveau")};
    int selected = 0;
    while (!app->removed) {
        char label[128];
        snprintf(label, sizeof(label), "%u/%u %.30s", app->index + 1, app->theme.count, app->theme.names[app->index]);
        int action = menu(title, home, 4, selected);
        if (action < 0 || action == 3) break;
        selected = action;
        if (action == 0) {
            int color = 0;
            while (!app->removed) {
                snprintf(label, sizeof(label), "%u/%u %.30s", app->index + 1, app->theme.count, app->theme.names[app->index]);
                action = menu(label, colors, 5, color);
                if (action < 0) break;
                color = action;
                if (action == 0) {
                    const char *const channels[] = {L("Red (0-255)", "红 (0-255)", "Rouge (0-255)"),
                        L("Green (0-255)", "绿 (0-255)", "Vert (0-255)"), L("Blue (0-255)", "蓝 (0-255)", "Bleu (0-255)")};
                    for (unsigned c = 0; c < 3; ++c) {
                        unsigned shift = (2 - c) * 8;
                        uint32_t *color = &app->theme.colors[app->index][app->column];
                        int value = (*color >> shift) & 255;
                        if (!numeric(label, channels[c], &value, 0, 255)) break;
                        *color = (*color & ~(255u << shift)) | (uint32_t)value << shift;
                        apply();
                    }
                } else if (action == 1) {
                    int index = (int)app->index + 1;
                    if (numeric(L("Select item", "选择项目", "Choisir un élément"), L("Item number", "项目编号", "Numéro"), &index, 1, (int)app->theme.count)) app->index = (unsigned)index - 1;
                } else if (action == 2 || action == 3) transform(action == 3);
                else if (action == 4) {
                    if (app->platform.stride == 1) message(L("CX II has a single color palette.", "CX II 只有一列配色。", "CX II n'a qu'une palette."));
                    else app->column ^= 1;
                }
            }
        } else if (action == 1) {
            int file = 0;
            while (!app->removed) {
                action = menu(L("Files", "文件", "Fichiers"), files, 4, file);
                if (action < 0) break;
                file = action;
                if (action == 0) {
                    char path[256];
                    if (app->dirty && !app->path[0]) save_as();
                    if (app->dirty && !save_theme()) { message(L("Save failed. Open was cancelled.", "保存失败，已取消打开。", "Échec de l'enregistrement. Ouverture annulée.")); continue; }
                    message(L("Select a .theme.tns file in the chooser. Its button is labelled Save; opening does not overwrite it.", "在选择器中选择 .theme.tns 文件。按钮标为“保存”，但打开不会覆盖文件。", "Choisissez un fichier .theme.tns. Le bouton indique Enregistrer, mais l'ouverture ne l'écrase pas."));
                    if (choose_path(path)) load_theme(path);
                } else if (action == 1) {
                    if (!app->path[0]) save_as();
                    else if (!save_theme()) message(L("Save failed. Keep this session open or use Save as.", "保存失败。请保持此会话打开，或使用“另存为”。", "Échec de l'enregistrement. Gardez la session ouverte ou utilisez Enregistrer sous."));
                } else if (action == 2) save_as();
                else if (action == 3) {
                    if (app->dirty && !app->path[0]) save_as();
                    if (app->dirty && !save_theme()) { message(L("Save failed. New was cancelled.", "保存失败，已取消新建。", "Échec de l'enregistrement. Création annulée.")); continue; }
                    memcpy(app->theme.colors, app->original, sizeof(app->original));
                    app->path[0] = 0;
                    apply();
                    save_as();
                }
            }
        } else options();
    }
}

static bool tick(void *data) {
    typeof(storage) *state = data;
    return state->ready && !state->foreground && state->request;
}

static void drawn_editor(void);

static void event(void *data, struct s_ns_event *ev) {
    app = data;
    if (!app->ready || app->foreground || !app->request || app->removed) return;
    app->request = false;
    app->foreground = true;
    native = true;
    clear_native_input();
    bool screen_saved = resident_copy_screen(app->screen);
    bool again;
    do {
        home();
        again = false;
        if (!app->removed) {
            if (app->dirty && !app->path[0]) save_as();
            if (app->dirty && app->path[0] && !save_theme()) {
                message(L("Save failed. Use Save as, or restore original colors before exiting.", "保存失败。请另存为，或在退出前恢复原始配色。", "Échec de l'enregistrement. Enregistrez sous un autre nom ou rétablissez les couleurs avant de quitter."));
                again = true;
            } else if (app->dirty) again = true;
            if (!again && !save_config()) message(L("Could not remember editor settings. Saved theme files are kept.", "无法记住编辑器设置。已保存的主题文件不受影响。", "Impossible de mémoriser les réglages. Les thèmes enregistrés sont conservés."));
        }
    } while (again);
    if (screen_saved) resident_present_screen(app->screen);
    native = false;
    app->foreground = false;
    ev->type = 0;
}

static void box(int x, int y, int w, int h, uint32_t c) { theme_ui_box(x, y, w, h, c); }
static void text(int x, int y, const char *s, uint32_t c) { theme_ui_text(x, y, s, c); }
static void frame(const char *heading) { theme_ui_clear(heading); }
static void present(void) {
    if (native) resident_present_screen(theme_ui_pixels());
    else lcd_blit(theme_ui_pixels(), SCR_320x240_565);
}

#define BACK 1u
#define ENTER 2u
#define UP 4u
#define DOWN 8u
#define LEFT 16u
#define RIGHT 32u
#define INVERT 64u
#define RANDOM 128u
#define MENU 256u
#define COLUMN 512u

static bool pressed(const t_key *key) {
    return native ? resident_key_down(key) : isKeyPressed(*key);
}

static unsigned matrix_keys(void) {
    unsigned k = 0;
    if (pressed(&KEY_NSPIRE_ESC)) k |= BACK;
    if (pressed(&KEY_NSPIRE_ENTER) || pressed(&KEY_NSPIRE_RET) || pressed(&KEY_NSPIRE_CLICK)) k |= ENTER;
    if (pressed(&KEY_NSPIRE_UP) || pressed(&KEY_NSPIRE_LEFTUP) || pressed(&KEY_NSPIRE_UPRIGHT)) k |= UP;
    if (pressed(&KEY_NSPIRE_DOWN) || pressed(&KEY_NSPIRE_DOWNLEFT) || pressed(&KEY_NSPIRE_RIGHTDOWN)) k |= DOWN;
    if (pressed(&KEY_NSPIRE_LEFT)) k |= LEFT;
    if (pressed(&KEY_NSPIRE_RIGHT)) k |= RIGHT;
    if (pressed(&KEY_NSPIRE_I)) k |= INVERT;
    if (pressed(&KEY_NSPIRE_R)) k |= RANDOM;
    if (pressed(&KEY_NSPIRE_MENU)) k |= MENU;
    if (pressed(&KEY_NSPIRE_TAB)) k |= COLUMN;
    return k;
}

static unsigned keys(void) { return native ? native_held : matrix_keys(); }

static unsigned input(unsigned *previous, unsigned *repeat) {
    unsigned value = keys(), result = 0;
    if (value != *previous) { *repeat = 0; result = value & ~*previous; }
    else if (value && ++*repeat >= 12 && !(*repeat % 2)) result = value & (UP | DOWN | LEFT | RIGHT);
    if (native) {
        result = native_pressed;
        native_pressed = 0;
    }
    *previous = value;
    return result;
}

static int matrix_hex_key(unsigned *previous) {
    static const t_key *const keys[] = {&KEY_NSPIRE_0, &KEY_NSPIRE_1, &KEY_NSPIRE_2, &KEY_NSPIRE_3,
        &KEY_NSPIRE_4, &KEY_NSPIRE_5, &KEY_NSPIRE_6, &KEY_NSPIRE_7, &KEY_NSPIRE_8, &KEY_NSPIRE_9,
        &KEY_NSPIRE_A, &KEY_NSPIRE_B, &KEY_NSPIRE_C, &KEY_NSPIRE_D, &KEY_NSPIRE_E, &KEY_NSPIRE_F};
    unsigned held = 0;
    int digit = -1;
    for (int i = 0; i < 16; ++i) {
        if (!pressed(keys[i])) continue;
        if (!previous) return i;
        held |= 1u << i;
        if (digit < 0 && !(*previous & (1u << i))) digit = i;
    }
    if (previous) *previous = held;
    return digit;
}

static void pause_ui(void) {
    if (!native) { msleep(30); return; }
    struct s_ns_event ev;
    int (*next)(struct s_ns_event *) = resident_native(e_get_event);
    if (next(&ev) != 1 || (ev.type != 8 && ev.type != 16)) return;
    unsigned action = 0;
    switch (ev.key) {
    case 0x17: case 0xf3: action = UP; break;
    case 0x37: case 0xf4: action = DOWN; break;
    case 0x07: case 0xf1: action = LEFT; break;
    case 0x27: case 0xf2: action = RIGHT; break;
    case 0x36: action = MENU; break;
    case 0xfb: action = ENTER; break;
    }
    switch (ev.ascii) {
    case 27: action = BACK; break;
    case 10: case 13: action = ENTER; break;
    case 9: action = COLUMN; break;
    case 'i': case 'I': action = INVERT; break;
    case 'r': case 'R': action = RANDOM; break;
    }
    if (action & (UP | DOWN | LEFT | RIGHT))
        native_shifted = ev.key >= 0xf1 && ev.key <= 0xf4;
    if (ev.type == 8) {
        if (!(native_held & action) || (action & (UP | DOWN | LEFT | RIGHT)))
            native_pressed |= action;
        native_held |= action;
    } else {
        if (!(native_held & action)) native_pressed |= action;
        native_held &= ~action;
    }
    int digit = ev.ascii >= '0' && ev.ascii <= '9' ? ev.ascii - '0' :
                ev.ascii >= 'a' && ev.ascii <= 'f' ? ev.ascii - 'a' + 10 :
                ev.ascii >= 'A' && ev.ascii <= 'F' ? ev.ascii - 'A' + 10 : -1;
    if (digit >= 0) {
        unsigned bit = 1u << digit;
        if (!(native_hex_held & bit)) native_hex_pressed = digit;
        if (ev.type == 8) native_hex_held |= bit;
        else native_hex_held &= ~bit;
    }
}

static void release_keys(void) {
    if (!native) { wait_no_key_pressed(); return; }
    while (native_held || native_hex_held || matrix_keys() || matrix_hex_key(NULL) >= 0) pause_ui();
    clear_native_input();
}

static int native_menu(const char *subtitle, const char *const *items, unsigned count, int initial) {
    if (!count) return -1;
    if (!theme_ui_open(true)) {
        message(L("Cannot open the menu display.", "无法打开菜单显示界面。", "Impossible d'afficher le menu."));
        return -1;
    }
    unsigned selected = initial >= 0 && (unsigned)initial < count ? (unsigned)initial : 0;
    unsigned previous = 0, repeat = 0;
    int result = -1;
    release_keys();
    for (;;) {
        unsigned key = input(&previous, &repeat);
        if (key & BACK) break;
        if (key & ENTER) { result = (int)selected; break; }
        int digit = native_hex_pressed;
        native_hex_pressed = -1;
        if (digit > 0 && (unsigned)digit <= count) { result = digit - 1; break; }
        if (key & (UP | LEFT)) selected = selected ? selected - 1 : count - 1;
        if (key & (DOWN | RIGHT)) selected = (selected + 1) % count;
        frame(subtitle);
        unsigned first = selected >= UI_VISIBLE_ROWS ? selected - UI_VISIBLE_ROWS + 1 : 0;
        for (unsigned i = first; i < count && i < first + UI_VISIBLE_ROWS; ++i)
            theme_ui_row(UI_LIST_Y + (int)(i - first) * UI_ROW_HEIGHT, items[i], i == selected);
        theme_ui_footer(L("1-9 / Arrows: select  Enter: open  Esc: back",
            "1-9 / 方向键选择  Enter 打开  Esc 返回",
            "1-9 / Flèches : choisir  Entrée : ouvrir  Échap : retour"));
        present();
        pause_ui();
    }
    release_keys();
    theme_ui_close();
    return result;
}

static void information(bool about) {
    const char *description = L("Edit the OS color palette.", "编辑系统配色。", "Édition des couleurs du système.");
    unsigned count = sizeof(help) / sizeof(*help);
    if (!native) {
        ui_information(title, description, help, count, "GPL-3.0-or-later", about);
        return;
    }
    if (!theme_ui_open(true)) {
        message(L("Cannot open the menu display.", "无法打开菜单显示界面。", "Impossible d'afficher le menu."));
        return;
    }
    unsigned help_pages = (count + UI_INFORMATION_ROWS - 1) / UI_INFORMATION_ROWS;
    unsigned page = about ? help_pages : 0;
    unsigned pages = ui_information_pages(count), previous = 0, repeat = 0;
    release_keys();
    for (;;) {
        unsigned key = input(&previous, &repeat);
        if (key & (BACK | ENTER | MENU)) break;
        if (key & LEFT) page = page ? page - 1 : pages - 1;
        if (key & (RIGHT | COLUMN)) page = (page + 1) % pages;
        UiInformationPage data;
        ui_information_page(&data, ui_language(), title, description, help, count, "GPL-3.0-or-later", page);
        char heading[96], *end = heading;
        const char *parts[] = {title, " - ", data.section, "  "};
        for (unsigned i = 0; i < sizeof(parts) / sizeof(*parts); ++i)
            for (const char *p = parts[i]; *p; ++p) *end++ = *p;
        unsigned values[] = {data.page + 1, data.pages};
        for (unsigned i = 0; i < 2; ++i) {
            char digits[3 * sizeof(unsigned)];
            unsigned value = values[i], n = 0;
            do { digits[n++] = '0' + value % 10; value /= 10; } while (value);
            while (n) *end++ = digits[--n];
            if (!i) *end++ = '/';
        }
        *end = 0;
        frame(heading);
        for (unsigned i = 0; i < data.count; ++i)
            theme_ui_hint(UI_LIST_Y + (int)i *
                (page < help_pages ? UI_TABLE_ROW_HEIGHT : UI_ROW_HEIGHT), data.lines[i]);
        theme_ui_footer(data.footer);
        present();
        pause_ui();
    }
    release_keys();
    theme_ui_close();
}

static void picker(void) {
    uint32_t old = app->theme.colors[app->index][app->column], value = old;
    unsigned channel = 0, previous = 0, repeat = 0;
    unsigned hex_held = 0;
    release_keys();
    for (;;) {
        unsigned key = input(&previous, &repeat);
        unsigned shift = (2 - channel) * 8, byte = (value >> shift) & 255;
        int digit = native ? native_hex_pressed : matrix_hex_key(&hex_held);
        if (native) native_hex_pressed = -1;
        if (key & BACK) break;
        if (key & ENTER) { app->theme.colors[app->index][app->column] = value; apply(); break; }
        if (key & LEFT) channel = (channel + 2) % 3;
        if (key & RIGHT) channel = (channel + 1) % 3;
        unsigned step = (native ? native_shifted : pressed(&KEY_NSPIRE_SHIFT)) ? 10 : 1;
        if (key & UP) byte = byte + step < 255 ? byte + step : 255;
        if (key & DOWN) byte = byte > step ? byte - step : 0;
        if (digit >= 0) byte = ((byte << 4) | (unsigned)digit) & 255;
        if ((key & (UP | DOWN)) || digit >= 0) value = (value & ~(255u << shift)) | byte << shift;
        if (key & INVERT) value ^= 0xffffff;
        if (key & RANDOM) { app->seed = app->seed * 1664525u + 1013904223u; value = app->seed & 0xffffff; }
        frame(app->theme.names[app->index]);
        text(24, 36, "R", ui_themes[0].fg);
        text(96, 36, "G", ui_themes[0].fg);
        text(168, 36, "B", ui_themes[0].fg);
        for (unsigned c = 0; c < 3; ++c) {
            unsigned b = (value >> ((2 - c) * 8)) & 255;
            char line[24];
            box(24 + (int)c * 72, 64, 42, 108, c == channel ? ui_themes[0].accent : ui_themes[0].highlight_bg);
            box(28 + (int)c * 72, 168 - (int)b * 100 / 255, 34, (int)b * 100 / 255, ui_themes[0].muted);
            snprintf(line, sizeof(line), "%02X / %u", b, b);
            text(22 + (int)c * 72, 176, line, ui_themes[0].fg);
        }
        box(250, 54, 60, 60, old); box(250, 134, 60, 60, value);
        text(250, 34, L("Old", "原色", "Avant"), ui_themes[0].fg); text(250, 114, L("New", "新色", "Après"), ui_themes[0].fg);
        theme_ui_hint(198, L("Arrows: RGB  0-9/A-F: hex", "方向键 RGB 0-9/A-F 输入", "Flèches : RGB 0-9/A-F : hexa"));
        theme_ui_footer(L("Enter: apply Esc: cancel I/R: invert/random", "Enter 应用 Esc 取消 I/R 反色/随机", "Entrée : appliquer Échap : annuler I/R : inv./aléa"));
        present(); pause_ui();
    }
    release_keys();
}

static void drawn_editor(void) {
    if (!theme_ui_open(native)) { message(L("Cannot open the editor display.", "无法打开编辑器显示界面。", "Impossible d'afficher l'éditeur.")); return; }
    unsigned previous = 0, repeat = 0, offset = 0;
    const unsigned visible = UI_VISIBLE_ROWS - 3;
    release_keys();
    while (!app->removed) {
        unsigned key = input(&previous, &repeat);
        unsigned step = (native ? native_shifted : pressed(&KEY_NSPIRE_SHIFT)) ? 10 : 1;
        if (key & BACK) break;
        if (key & UP) app->index = (app->index + app->theme.count - step) % app->theme.count;
        if (key & DOWN) app->index = (app->index + step) % app->theme.count;
        if ((key & LEFT) && offset) --offset;
        if ((key & RIGHT) && offset < 40) ++offset;
        if (key & COLUMN) { if (app->platform.stride == 2) app->column ^= 1; }
        if (key & ENTER) {
            picker();
            previous = repeat = 0;
        }
        if (key & INVERT) { theme_invert(&app->theme, 0, app->theme.count, app->column); apply(); }
        if (key & RANDOM) { theme_random(&app->theme, 0, app->theme.count, app->column, &app->seed); apply(); }
        if (key & MENU) {
            theme_ui_close();
            native_editor();
            if (app->removed) return;
            if (!theme_ui_open(native)) {
                message(L("Cannot open the editor display.", "无法打开编辑器显示界面。", "Impossible d'afficher l'éditeur."));
                return;
            }
            release_keys();
            previous = repeat = 0;
        }
        char line[384];
        snprintf(line, sizeof(line), "ThemeEditor   %u/%u   %s%s", app->index + 1, app->theme.count,
                 app->column ? L("Color", "彩色", "Couleur") : L("B&W", "黑白", "N&B"), app->dirty ? " *" : "");
        frame(line);
        unsigned first = app->index >= visible ? app->index - visible + 1 : 0;
        for (unsigned i = first; i < app->theme.count && i < first + visible; ++i) {
            int y = UI_LIST_Y + (int)(i - first) * UI_ROW_HEIGHT;
            const char *name = app->theme.names[i];
            size_t len = strlen(name);
            snprintf(line, sizeof(line), "%.48s", name + (offset < len ? offset : len));
            theme_ui_row(y, line, i == app->index);
            box(294, y + 1, 16, 14, app->theme.colors[i][app->column]);
        }
        snprintf(line, sizeof(line), "RGB #%06lX   %s", (unsigned long)app->theme.colors[app->index][app->column],
                 app->path[0] ? app->path : L("Unsaved theme", "未保存主题", "Thème non enregistré"));
        theme_ui_hint(165, line);
        theme_ui_hint(186, L("Enter: RGB I/R: invert/random ALL Tab: column", "Enter RGB I/R 全部反色/随机 Tab 列", "Entrée RGB I/R inv./aléa TOUT Tab colonne"));
        theme_ui_footer(L("Menu: files/options  Esc: back", "Menu 文件/选项  Esc 返回", "Menu : fichiers/options  Échap : retour"));
        present(); pause_ui();
    }
    release_keys();
    theme_ui_close();
}

static void home(void) {
    const char *const items[] = {
        L("Edit colors", "编辑配色", "Modifier les couleurs"),
        L("Color and file actions", "配色与文件操作", "Actions couleurs et fichiers"),
        L("Options", "选项", "Options"), L("Help", "帮助", "Aide"),
        L("About", "关于", "À propos"), L("Exit", "退出", "Quitter")
    };
    int selected = 0;
    while (!app->removed) {
        selected = menu(title, items, 6, selected);
        if (selected < 0 || selected == 5) return;
        if (selected == 0) {
            if (app->mode == 1 || (native && app->mode == 0)) native_editor();
            else drawn_editor();
        } else if (selected == 1) native_editor();
        else if (selected == 2) options();
        else information(selected == 4);
    }
}

static bool originals(void) {
    uint32_t header[4] = {0x6e54484du, app->platform.marker, app->theme.count, theme_hash(&app->theme)};
    unsigned size = sizeof(header) + sizeof(app->original);
    int n = read_file(ORIGINAL_PATH, file_data, size);
    if (n == -2) {
        memcpy(app->original, app->theme.colors, sizeof(app->original));
        memcpy(file_data, header, sizeof(header));
        memcpy(file_data + sizeof(header), app->original, sizeof(app->original));
        return save_file(ORIGINAL_PATH, file_data, size);
    }
    if (n != (int)size || memcmp(file_data, header, sizeof(header))) return false;
    memcpy(app->original, file_data + sizeof(header), sizeof(app->original));
    return true;
}

static void load_config(void) {
    int n = read_file(app->config, file_data, 511);
    if (n < 0) return;
    file_data[n] = 0;
    unsigned index, mode, patch, column;
    char path[256], program[128];
    if (sscanf(file_data, "nKits ThemeEditor 1\n%255[^\n]\n%u %u %u %u\n%127[^\n]", path,
               &index, &mode, &patch, &column, program) == 6 && index < app->theme.count &&
        mode <= 2 && patch <= 1 && column <= 1 &&
        (!strncmp(path, "/documents/", 11) || !strcmp(path, "-"))) {
        strcpy(app->path, strcmp(path, "-") ? path : "");
        strcpy(app->program, strcmp(program, "-") ? program : "");
        app->index = index; app->mode = mode; app->patch = patch;
        app->column = app->platform.stride == 1 ? 1 : column;
    }
}

static int finish(bool fresh, int status) {
    app->foreground = false;
    quiet = false;
    if (fresh) _exit(status);
    return status;
}

int app_run(int argc, char **argv) {
    bool fresh = false;
    const char *error;
    ui_language_init();
    native = false;
    theme_ui_init();
    quiet = nl_isstartup();
    app = resident_find(0x6e54484du, NKITS_BUILD_ID, sizeof(storage), &error);
    if (error) { message(error); quiet = false; return 1; }
    char config[FILENAME_MAX], legacy[FILENAME_MAX];
    const char *documents = config_documents(get_documents_dir());
    if (!browser_join_path(legacy, sizeof(legacy), documents, "themeeditor.cfg") ||
        !config_path(config, sizeof(config), documents, "themeeditor.cfg", legacy)) {
        message(L("Cannot move editor settings to ndless/nkits.",
            "无法将编辑器设置移至 ndless/nkits。", "Impossible de déplacer les réglages vers ndless/nkits."));
        quiet = false;
        return 1;
    }
    if (!app) app = resident_install(0x6e54484du, NKITS_BUILD_ID, &storage, sizeof(storage), tick, event, &fresh, &error);
    if (!app) { if (!quiet) ui_message(title, ui_error(error)); quiet = false; return 1; }
    if (fresh) app->menu_action = menu_callback;
    app->foreground = true;
    strcpy(app->config, config);
    app->redraw = false;
    bool initialized = !app->ready || app->removed;
    if (initialized) {
        app->ready = false;
        if (!theme_platform_open(&app->platform, &app->theme, &error)) { message(error); return finish(fresh, 1); }
        app->column = 1; app->index = app->mode = 0; app->patch = true;
        strcpy(app->path, "/documents/mytheme.theme.tns");
        if (!originals()) {
            message(L("Cannot preserve original colors. Check themeeditor.original and its .themeeditor.backup file. No theme was applied.", "无法保留原始配色。请检查 themeeditor.original 及其 .themeeditor.backup 文件。未应用主题。", "Impossible de conserver les couleurs d'origine. Vérifiez themeeditor.original et sa copie .themeeditor.backup. Aucun thème appliqué."));
            return finish(fresh, 1);
        }
        if (!app->screen) app->screen = malloc(320 * 240 * sizeof(*app->screen));
        if (!app->screen) { message(L("Cannot preserve the OS display: not enough memory.", "内存不足，无法保留系统显示画面。", "Mémoire insuffisante pour conserver l'écran système.")); return finish(fresh, 1); }
        load_config();
        app->ready = true;
        app->removed = false;
        app->seed = resident_seconds() ^ app->platform.marker;
    }
    bool uninstall_name = false;
    if (argc > 0 && argv[0]) {
        const char *base = strrchr(argv[0], '/');
        base = base ? base + 1 : argv[0];
        uninstall_name = !strcmp(base, "uninstall.tns");
        if (!uninstall_name) {
            size_t len = strlen(base);
            if (len > 4 && len - 4 < sizeof(app->program)) {
                char candidate[128];
                memcpy(candidate, base, len - 4); candidate[len - 4] = 0;
                cfg_register_fileext("theme", candidate);
                cfg_open();
                const char *registered = cfg_get("ext.theme");
                if (registered && !strcmp(registered, candidate)) strcpy(app->program, candidate);
                else if (!registered || strcmp(registered, app->program)) app->program[0] = 0;
                cfg_close();
            }
        }
    }
    if (uninstall_name) { uninstall(); return finish(fresh, 0); }
    if (argc > 1 && argv[1] && strlen(argv[1]) < sizeof(app->path)) load_theme(argv[1]);
    else if ((fresh || initialized) && app->path[0]) {
        int fd = file_open(app->path, O_RDONLY);
        if (fd >= 0) { file_close(fd); load_theme(app->path); }
    }
    if (app->patch && !settings_menu(&app->platform.menu, SETTINGS_THEME, true, app->menu_action, &error)) message(error);
    if (quiet) { save_config(); return finish(fresh, 0); }
    bool screen_saved = resident_copy_screen(app->screen);
    bool again;
    do {
        home();
        again = false;
        if (!app->removed) {
            if (app->dirty && !app->path[0]) save_as();
            if (app->dirty && app->path[0] && !save_theme()) {
                message(L("Save failed. Colors remain in memory. Use Save as, or restore original colors before exiting.", "保存失败，配色仍在内存中。请另存为，或在退出前恢复原始配色。", "Échec de l'enregistrement. Couleurs en mémoire. Enregistrez sous un autre nom ou rétablissez les couleurs avant de quitter."));
                again = true;
            } else if (app->dirty) again = true;
            if (!again && !save_config()) message(L("Could not remember editor settings. Saved theme files are kept.", "无法记住编辑器设置。已保存的主题文件不受影响。", "Impossible de mémoriser les réglages. Les thèmes enregistrés sont conservés."));
        }
    } while (again);
    app->foreground = false;
    wait_no_key_pressed();
    if (screen_saved) lcd_blit(app->screen, SCR_320x240_565);
    if (app->redraw) repaint();
    return finish(fresh, 0);
}
