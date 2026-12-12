#ifndef NKITS_BROWSER_UI_H
#define NKITS_BROWSER_UI_H

#include "browser.h"
#include "repeat.h"
#include "ui.h"

#include <libndls.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *browser_base_name(const char *path) {
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

static int browser_select(UiCanvas *canvas, const char *directory, const BrowserItem *items,
                          size_t count, size_t selected) {
    const UiTheme *theme = &ui_themes[0];
    const size_t rows = UI_VISIBLE_ROWS - 1;
    KeyRepeat repeat = {0};
    size_t top = 0;
    char title[BROWSER_NAME_MAX + 16];
    snprintf(title, sizeof(title), ui_text("Open: %s", "打开：%s", "Ouvrir : %s"),
             browser_base_name(directory));
    for (;;) {
        if (top > selected) top = selected;
        if (selected >= top + rows) top = selected - rows + 1;
        ui_canvas_begin(canvas);
        ui_draw_header(canvas->gc, theme, title);
        ui_draw_row_text(canvas->gc, directory, 8, UI_LIST_Y, 304, Regular9, theme->muted);
        for (size_t row = 0; row < rows && top + row < count; ++row) {
            size_t index = top + row;
            ui_draw_file_row(canvas->gc, theme, UI_LIST_Y + UI_ROW_HEIGHT + (int)row * UI_ROW_HEIGHT,
                             items[index].name, items[index].is_directory, index == selected);
        }
        if (!count)
            ui_draw_row_text(canvas->gc, ui_text("(empty directory)", "（空目录）", "(dossier vide)"),
                             10, UI_LIST_Y + UI_ROW_HEIGHT, 300, Regular10, theme->muted);
        ui_draw_footer(canvas->gc, theme, ui_text("Enter open/enter dir  Esc up/back", "Enter 打开　Esc 返回上级",
                                                  "Entrée ouvrir  Esc dossier parent/retour"));
        ui_canvas_end(canvas);
        lcd_blit(ui_canvas_pixels(canvas), SCR_320x240_565);

        for (unsigned elapsed = 0;; elapsed = 10) {
            int direction = isKeyPressed(KEY_NSPIRE_UP) ? 1 : isKeyPressed(KEY_NSPIRE_DOWN) ? 2 : 0;
            if (key_repeat(&repeat, direction, true, elapsed) && count > 1) {
                if (direction == 1) selected = selected ? selected - 1 : count - 1;
                else selected = selected + 1 < count ? selected + 1 : 0;
                break;
            }
            if (!direction && count && (isKeyPressed(KEY_NSPIRE_RET) || isKeyPressed(KEY_NSPIRE_ENTER) ||
                                        isKeyPressed(KEY_NSPIRE_CLICK))) {
                wait_no_key_pressed();
                return (int)selected;
            }
            if (isKeyPressed(KEY_NSPIRE_ESC)) {
                wait_no_key_pressed();
                return -1;
            }
            msleep(10);
        }
    }
}

static char *browser_choose_file(UiCanvas *canvas, const char *initial, size_t capacity) {
    char directory[capacity], full[capacity];
    const char *documents = get_documents_dir();
    const char *error = ui_text("Open failed", "打开失败", "Ouverture impossible");
    const char *focus = NULL;
    char *result = NULL;
    if (!browser_initial_directory(directory, sizeof(directory), initial, documents)) return NULL;
    BrowserItem *items = malloc(BROWSER_MAX_ITEMS * sizeof(*items));
    if (!items) {
        ui_message(error, ui_text("Not enough memory for file browser", "文件浏览器内存不足",
                                  "Mémoire insuffisante pour le navigateur"));
        return NULL;
    }
    for (;;) {
        size_t count;
        if (!browser_load_directory(directory, items, &count, sizeof(directory))) {
            ui_message(error, ui_text("Cannot read this directory", "无法读取此目录", "Impossible de lire ce dossier"));
            break;
        }
        size_t selected = focus ? browser_find_item(items, count, focus) : 0;
        int index = browser_select(canvas, directory, items, count, selected);
        if (index < 0) {
            if (!strcmp(directory, documents)) break;
            strcpy(full, directory);
            focus = browser_base_name(full);
            browser_parent_directory(directory, documents);
        } else if (!browser_join_path(full, sizeof(full), directory, items[index].name)) {
            ui_message(error, ui_text("Selected path is too long", "所选路径过长", "Le chemin choisi est trop long"));
        } else if (items[index].is_directory) {
            strcpy(directory, full);
            focus = NULL;
        } else {
            size_t length = strlen(full);
            result = malloc(length + 1);
            if (result) memcpy(result, full, length + 1);
            else ui_message(error, ui_text("Not enough memory for selected path", "所选路径内存不足",
                                           "Mémoire insuffisante pour le chemin choisi"));
            break;
        }
    }
    free(items);
    return result;
}

#endif
