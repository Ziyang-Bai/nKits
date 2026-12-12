/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "app.h"
#include "resident.h"
#include "resident_build.h"
#include "version.h"
#include "ui.h"

#include <unistd.h>

#define NHIDE_ID 0x6e484944u

typedef struct {
    bool enabled;
    ResidentExplorer policy;
} Hide;

static Hide state;
static const char title[] = "nHide";

static const char *const help[][3] = {
    {"Hold =\tOpen My Documents", "按住 =\t打开“我的文档”", "Maintenir =\tOuvrir Mes classeurs"},
    {"Hide files\tCut and paste", "隐藏文件\t使用剪切和粘贴", "Cacher les fichiers\tCouper et coller"},
    {"Destination\tYour own folder", "目标位置\t自己创建的文件夹", "Destination\tVotre dossier personnel"},
    {"Destination\tOutside /documents", "目标位置\t须位于 /documents 外", "Destination\tHors de /documents"},
    {"Restore files\tMove them back", "恢复文件\t将文件移回原处", "Restaurer\tRemettre les fichiers"},
    {"System folders\tLeave unchanged", "系统文件夹\t请保持原样", "Dossiers système\tNe pas modifier"},
    {"Before removal\tRestore hidden files", "移除 nHide 前\t先恢复隐藏文件", "Avant de retirer nHide\tRestaurer les fichiers"},
    {"nProtect enabled\tAlso hold its secret keys", "启用 nProtect 时\t也须按住其秘密组合键", "nProtect actif\tMaintenir aussi ses touches"},
    {"Exit\tRoot access stays active", "退出界面\t根目录入口仍然生效", "Quitter\tAccès racine toujours actif"},
    {"Inspired by\tExcale's nHide", "功能参考\tExcale 的 nHide", "D'après\tnHide d'Excale"}
};

static ResidentExplore explore(void *data) {
    const Hide *hide = data;
    return hide->enabled && resident_key_down(&KEY_NSPIRE_EQU) ?
        RESIDENT_EXPLORE_ROOT : RESIDENT_EXPLORE_DOCUMENTS;
}

static void configure(Hide *hide) {
    int enabled = hide->enabled;
    UiField fields[] = {
        {.label = ui_text("Root access", "根目录入口", "Accès racine"),
         .type = UI_FIELD_CHECK, .value = &enabled},
        {.label = ui_text("Hold = to open the root.", "按住 = 打开“我的文档”。",
            "Maintenir = pour ouvrir la racine."), .type = UI_FIELD_LABEL},
        {.label = ui_text("Leave system folders unchanged.", "系统文件夹请保持原样。",
            "Garder les dossiers système intacts."), .type = UI_FIELD_LABEL}
    };
    if (!ui_form("nHide " NKITS_VERSION, fields, sizeof(fields) / sizeof(*fields))) return;
    if ((enabled != 0) != hide->enabled) {
        unsigned mask = resident_lock();
        hide->enabled = enabled != 0;
        resident_unlock(mask);
        const char *error = NULL;
        if (!resident_explorer(NHIDE_ID, hide->policy, &error)) {
            mask = resident_lock();
            hide->enabled = false;
            resident_unlock(mask);
            ui_message(title, error ? ui_error(error) : ui_text(
                "Cannot change root access.", "无法更改根目录入口。", "Accès racine indisponible."));
        }
    }
}

static void menu(Hide *hide) {
    UiCanvas canvas;
    int selected = 0;
    const char *items[] = {
        ui_text("Root-access settings", "根目录入口设置", "Réglages d'accès racine"),
        ui_text("Help", "帮助", "Aide"),
        ui_text("About", "关于", "À propos"),
        ui_text("Exit", "退出", "Quitter")
    };
    if (!ui_canvas_open(&canvas)) {
        show_msgbox(title, ui_text("Cannot open menu.", "无法打开菜单。", "Menu indisponible."));
        return;
    }
    for (;;) {
        selected = ui_menu(&canvas, title, items, 4, selected);
        if (selected < 0 || selected == 3) break;
        if (selected == 0) configure(hide);
        else ui_information(title, ui_text(
            "Root access for moving hidden files.",
            "访问根目录以移动隐藏文件。",
            "Accès racine pour déplacer les fichiers cachés."),
            help, sizeof(help) / sizeof(*help), "GPL-3.0-or-later", selected == 2);
    }
    ui_canvas_close(&canvas);
}

int app_run(int argc, char **argv) {
    const char *error = NULL;
    bool fresh = false;
    bool startup = nl_isstartup();
    ui_language_init();
    Hide *hide;
    (void)argc;
    (void)argv;
    hide = resident_install(NHIDE_ID, NKITS_BUILD_ID, &state, sizeof(state),
                            NULL, NULL, &fresh, &error);
    if (!hide) {
        if (!startup) ui_message(title, error ? ui_error(error) :
            ui_text("Cannot install nHide.", "无法安装 nHide。", "Impossible d'installer nHide."));
        return 1;
    }
    if (fresh) {
        hide->enabled = true;
        hide->policy = explore;
    }
    if (!resident_explorer(NHIDE_ID, hide->policy, &error)) {
        hide->enabled = false;
        if (!startup) ui_message(title, error ? ui_error(error) : ui_text(
            "Explorer unsupported on this OS.", "此系统不支持原生文件浏览器。",
            "Explorateur non pris en charge sur cet OS."));
        if (fresh) _exit(1);
        return 1;
    }
    if (!startup) {
        menu(hide);
        wait_no_key_pressed();
    }
    if (fresh) _exit(0);
    return 0;
}
