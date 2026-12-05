#include "ui.h"
#include "version.h"

#include <libndls.h>
#include "common/draw.h"
#include "common/ui.h"
#include "common/association.h"
#include "common/browser.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define L(en, zh) ui_text(en, zh, en)

#define GRID_FONT SerifRegular7
#define ROW_Y 45
static int row_height;
static int digit_width, ascii_width;
static int hex_x, hex_step, ascii_x;
static Gc graphics;
static UiCanvas canvas;
static const UiTheme *theme = &ui_themes[0];


static void begin_screen(const char *title) {
    ui_canvas_begin(&canvas);
    ui_draw_header(graphics, theme, title);
}

static void finish_screen(const char *hint) {
    if (hint) ui_draw_footer(graphics, theme, hint);
    ui_canvas_end(&canvas);
    lcd_blit(ui_canvas_pixels(&canvas), SCR_320x240_565);
}

static void draw_cells(int x, int y, const char *text, int width, int bg, int fg) {
    char cell[2] = {0, 0};
    while (*text) {
        cell[0] = *text++;
        ui_fill(graphics, x, y, width, row_height, bg);
        ui_draw_text(graphics, cell, x, y, GRID_FONT, fg);
        x += width;
    }
}

static const char *base_name(const char *path) {
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

bool ui_init(Ui *ui) {
    unsigned value;
    static const uint16_t sample[] = {'M', 'g', 0};
    if (!ui) return false;
    ui_language_init();
    if (!ui_canvas_open(&canvas)) return false;
    graphics = canvas.gc;
    ui_canvas_begin(&canvas);
    gui_gc_setFont(graphics, GRID_FONT);
    row_height = gui_gc_getStringSmallHeight(graphics, GRID_FONT, (char *)sample, 0, 2) + 2;
    digit_width = ascii_width = 1;
    for (value = 32; value <= 126; ++value) {
        uint16_t cell[2] = {value, 0};
        int width = gui_gc_getStringWidth(graphics, GRID_FONT, (char *)cell, 0, 1);
        if (width > ascii_width) ascii_width = width;
        if (((value >= '0' && value <= '9') || (value >= 'A' && value <= 'F')) &&
            width > digit_width) digit_width = width;
    }
    ui_canvas_end(&canvas);
    ui->initialized = true;
    return true;
}

void ui_destroy(Ui *ui) {
    if (ui && ui->initialized) {
        ui_canvas_close(&canvas);
        graphics = NULL;
        ui->initialized = false;
    }
}

static void draw_cursor(Editor *editor, int y, unsigned column) {
    int x, width;
    if (editor->mode == EDIT_MODE_HEX) {
        x = hex_x + (int)column * hex_step + (editor->high_nibble ? 0 : digit_width);
        width = digit_width;
    } else {
        x = ascii_x + (int)column * ascii_width;
        width = ascii_width;
    }
    ui_fill(graphics, x, y + row_height - 2, width, 2, theme->bg);
}

void ui_draw(Ui *ui, Editor *editor, const char *message) {
    FileBuffer *buffer;
    uint64_t size;
    uint8_t current = 0;
    bool have_current;
    char text[128], size_text[32];
    unsigned row, offset_digits = 8;
    uint64_t high;

    if (!ui || !ui->initialized || !editor) return;
    buffer = editor->buffer;
    editor->visible_rows = (UI_EDITOR_STATUS_Y - ROW_Y) / row_height;
    editor_ensure_visible(editor);
    size = file_buffer_size(buffer);
    have_current = size != 0 && editor_current_byte(editor, &current);
    for (high = size ? (size - 1) >> 32 : 0; high; high >>= 4) ++offset_digits;
    hex_x = (int)offset_digits * digit_width + 12;
    ascii_x = UI_WIDTH - 4 - NHEX_BYTES_PER_ROW * ascii_width;
    hex_step = (ascii_x - hex_x - 8) / NHEX_BYTES_PER_ROW;

    ui_canvas_begin(&canvas);
    ui_draw_editor_header(graphics, theme, "nHex", base_name(file_buffer_path(buffer)),
                           file_buffer_modified(buffer), editor->mode == EDIT_MODE_ASCII ?
                           "ASCII" : (editor->high_nibble ? "HEX:H" : "HEX:L"));
    ui_fill(graphics, 0, 25, UI_WIDTH, ROW_Y - 25, 0xf3f3f3);
    ui_fill(graphics, 0, ROW_Y, hex_x - 5, UI_EDITOR_STATUS_Y - ROW_Y, 0xf3f3f3);
    ui_fill(graphics, hex_x - 5, 25, 1, UI_EDITOR_STATUS_Y - 25, 0xdddddd);
    ui_fill(graphics, ascii_x - 4, 25, 1, UI_EDITOR_STATUS_Y - 25, 0xdddddd);
    ui_draw_row_text(graphics, L("OFFSET", "偏移"), 4, UI_LIST_Y, hex_x - 9, GRID_FONT, theme->muted);
    for (row = 0; row < NHEX_BYTES_PER_ROW; ++row) {
        snprintf(text, sizeof(text), "%02X", row);
        draw_cells(hex_x + (int)row * hex_step, 29, text, digit_width,
                   0xf3f3f3, theme->muted);
    }
    ui_draw_text(graphics, "ASCII", ascii_x, 29, GRID_FONT, theme->muted);

    for (row = 0; row < editor->visible_rows; ++row) {
        uint64_t row_offset = editor->top_offset + (uint64_t)row * NHEX_BYTES_PER_ROW;
        int y = ROW_Y + (int)row * row_height;
        unsigned column;
        if (row_offset >= size) {
            break;
        }
        int background = row & 1 ? 0xf8f8f8 : theme->bg;
        ui_fill(graphics, hex_x - 4, y, ascii_x - hex_x, row_height, background);
        ui_fill(graphics, ascii_x, y, UI_WIDTH - ascii_x, row_height, background);
        snprintf(text, sizeof(text), "%0*llX", (int)offset_digits, (unsigned long long)row_offset);
        draw_cells(4, y, text, digit_width, 0xf3f3f3, theme->muted);

        for (column = 0; column < NHEX_BYTES_PER_ROW; ++column) {
            uint64_t offset = row_offset + column;
            uint8_t value;
            char ascii[2];
            bool cursor;
            int hex_background = background;
            int hex_foreground = theme->fg;
            int ascii_background = background;
            int ascii_foreground = theme->fg;

            if (offset >= size || !file_buffer_read(buffer, offset, &value)) {
                break;
            }
            cursor = offset == editor->cursor_offset;
            if (cursor) {
                if (editor->mode == EDIT_MODE_HEX) {
                    hex_background = theme->accent;
                    hex_foreground = theme->bg;
                    ascii_background = theme->highlight_bg;
                } else {
                    ascii_background = theme->accent;
                    ascii_foreground = theme->bg;
                    hex_background = theme->highlight_bg;
                }
            }

            snprintf(text, sizeof(text), "%02X", value);
            draw_cells(hex_x + (int)column * hex_step, y, text,
                       digit_width, hex_background, hex_foreground);
            ascii[0] = value >= 0x20 && value <= 0x7e ? (char)value : '.';
            ascii[1] = '\0';
            draw_cells(ascii_x + (int)column * ascii_width, y, ascii,
                       ascii_width, ascii_background, ascii_foreground);
            if (cursor) {
                draw_cursor(editor, y, column);
            }
        }
    }
    if (have_current)
        snprintf(text, sizeof(text), "@%016llX  %02X",
                 (unsigned long long)editor->cursor_offset, current);
    else snprintf(text, sizeof(text), "@%016llX  --", (unsigned long long)editor->cursor_offset);
    snprintf(size_text, sizeof(size_text), "%llu B", (unsigned long long)size);
    ui_draw_editor_status(graphics, theme, text, size_text);

    finish_screen(message && message[0] ? message : L("Tab mode  Ctrl+S save  Ctrl+O open", "Tab 模式　Ctrl+S 保存　Ctrl+O 打开"));
}

#define BROWSER_VISIBLE_ROWS (UI_VISIBLE_ROWS - 1)


static int wait_browser_key(void) {
    for (;;) {
        if (isKeyPressed(KEY_NSPIRE_UP)) return 1;
        if (isKeyPressed(KEY_NSPIRE_DOWN)) return 2;
        if (isKeyPressed(KEY_NSPIRE_RET) || isKeyPressed(KEY_NSPIRE_ENTER) ||
            isKeyPressed(KEY_NSPIRE_CLICK)) return 3;
        if (isKeyPressed(KEY_NSPIRE_ESC)) return 4;
        msleep(10);
    }
}


static char *browse_for_file(Ui *ui, const char *initial_path) {
    BrowserItem *items;
    char directory[NHEX_PATH_MAX];
    char parent_selection[BROWSER_NAME_MAX] = "";
    const char *documents = get_documents_dir();
    size_t count = 0;
    size_t selected = 0;
    size_t top = 0;
    char *result = NULL;

    if (!ui || !ui->initialized ||
        !browser_initial_directory(directory, sizeof(directory), initial_path, documents)) {
        return NULL;
    }
    items = (BrowserItem *)malloc(BROWSER_MAX_ITEMS * sizeof(*items));
    if (!items) {
        ui_message(L("Open failed", "打开失败"), L("Not enough memory for file browser", "文件浏览器内存不足"));
        return NULL;
    }
    for (;;) {
        char text[NHEX_PATH_MAX + 16];
        size_t row;
        int key;
        if (!browser_load_directory(directory, items, &count, sizeof(directory))) {
            ui_message(L("Open failed", "打开失败"), L("Cannot read this directory", "无法读取此目录"));
            break;
        }
        if (parent_selection[0]) {
            selected = browser_find_item(items, count, parent_selection);
            parent_selection[0] = '\0';
        }
        if (selected >= count) selected = count ? count - 1 : 0;
        if (top > selected) top = selected;
        if (selected >= top + BROWSER_VISIBLE_ROWS) {
            top = selected - BROWSER_VISIBLE_ROWS + 1;
        }

        snprintf(text, sizeof(text), L("Open: %s", "打开：%s"), base_name(directory));
        begin_screen(text);
        ui_draw_row_text(graphics, directory, 8, UI_LIST_Y, 304, Regular9, theme->muted);
        for (row = 0; row < BROWSER_VISIBLE_ROWS && top + row < count; ++row) {
            size_t index = top + row;
            ui_draw_file_row(graphics, theme, UI_LIST_Y + UI_ROW_HEIGHT + (int)row * UI_ROW_HEIGHT,
                             items[index].name, items[index].is_directory, index == selected);
        }
        if (!count) ui_draw_row_text(graphics, L("(empty directory)", "（空目录）"), 10,
                                      UI_LIST_Y + UI_ROW_HEIGHT, 300, Regular10, theme->muted);
        finish_screen(L("Enter open/enter dir  Esc up/back", "Enter 打开　Esc 返回上级"));

        key = wait_browser_key();
        wait_no_key_pressed();
        if (key == 1 && count) {
            selected = selected > 0 ? selected - 1 : count - 1;
        } else if (key == 2 && count) {
            selected = selected + 1 < count ? selected + 1 : 0;
        } else if (key == 3 && count) {
            char full_path[NHEX_PATH_MAX];
            if (!browser_join_path(full_path, sizeof(full_path), directory, items[selected].name)) {
                ui_message(L("Open failed", "打开失败"), L("Selected path is too long", "所选路径过长"));
            } else if (items[selected].is_directory) {
                strcpy(directory, full_path);
                selected = top = 0;
            } else {
                size_t length = strlen(full_path);
                result = (char *)malloc(length + 1);
                if (result) {
                    memcpy(result, full_path, length + 1);
                } else {
                    ui_message(L("Open failed", "打开失败"), L("Not enough memory for selected path", "所选路径内存不足"));
                }
                break;
            }
        } else if (key == 4) {
            if (!strcmp(directory, documents)) {
                break;
            }
            snprintf(parent_selection, sizeof(parent_selection), "%s", base_name(directory));
            browser_parent_directory(directory, documents);
            selected = top = 0;
        }
    }
    free(items);
    return result;
}


int ui_confirm_save(Ui *ui) {
    const char *items[] = {L("Save", "保存"), L("Discard changes", "放弃更改"), L("Cancel", "取消")};
    int choice;
    if (!ui || !ui->initialized) return 3;
    choice = ui_menu(&canvas, L("nHex - Save changes?", "nHex - 保存更改？"), items, 3, 0);
    return choice < 0 ? 3 : choice + 1;
}

char *ui_prompt(const char *title, const char *label, const char *initial) {
    char *value = malloc(NHEX_PATH_MAX);
    if (!value) return NULL;
    if (!ui_input_text(title, label, initial ? initial : "", value, NHEX_PATH_MAX)) {
        free(value);
        return NULL;
    }
    return value;
}

static void show_information_pages(Ui *ui, bool about);


char *ui_choose_file(Ui *ui, const char *initial_path, bool *create) {
    const char *items[] = {
        L("Browse files", "浏览文件"), L("Enter path", "输入路径"), L("Create file", "新建文件"), L("Help", "帮助"), L("About nHex", "关于 nHex"),
        L("File associations", "文件关联"), L("Cancel", "取消")
    };
    unsigned selected = 0;
    if (create) *create = false;
    for (;;) {
        char *path;
        int action;
        action = ui_menu(&canvas, L("nHex - Open", "nHex - 打开"), items, sizeof(items) / sizeof(items[0]), selected);
        if (action < 0) return NULL;
        selected = (unsigned)action++;
        if (action == 1) {
            path = browse_for_file(ui, initial_path);
            if (path) return path;
        } else if (action == 2) {
            path = ui_prompt(L("nHex - Open", "nHex - 打开"), L("File path", "文件路径"),
                             initial_path && initial_path[0] ? initial_path : get_documents_dir());
            if (path) return path;
        } else if (action == 3) {
            char suggested[NHEX_PATH_MAX];
            snprintf(suggested, sizeof(suggested), "%s/new.bin", get_documents_dir());
            path = ui_prompt(L("nHex - New File", "nHex - 新建文件"), L("New file path", "新文件路径"), suggested);
            if (path) {
                if (create) *create = true;
                return path;
            }
        } else if (action == 4) {
            show_information_pages(ui, false);
        } else if (action == 5) {
            show_information_pages(ui, true);
        } else if (action == 6) {
            association_show("bin");
        } else {
            return NULL;
        }
    }
}

static int wait_information_key(void) {
    for (;;) {
        if (isKeyPressed(KEY_NSPIRE_LEFT)) return -1;
        if (isKeyPressed(KEY_NSPIRE_RIGHT) || isKeyPressed(KEY_NSPIRE_TAB)) return 1;
        if (isKeyPressed(KEY_NSPIRE_ESC) || isKeyPressed(KEY_NSPIRE_MENU) ||
            isKeyPressed(KEY_NSPIRE_RET) || isKeyPressed(KEY_NSPIRE_ENTER) ||
            isKeyPressed(KEY_NSPIRE_CLICK)) return 0;
        msleep(10);
    }
}

static const char *const help_lines[][2] = {
    {"Navigation", "导航"},
    {"Arrows        Move cursor", "方向键　移动光标"},
    {"Shift+Up/Dn   Page up/down", "Shift+上下　翻页"},
    {"Ctrl+Left     Row start", "Ctrl+左　行首"},
    {"Ctrl+Right    Row end", "Ctrl+右　行尾"},
    {"Editing", "编辑"},
    {"Tab           HEX / ASCII", "Tab　切换 HEX / ASCII"},
    {"0-9 A-F       Enter hex digit", "0-9 A-F　输入十六进制数"},
    {"ASCII keys    Enter character", "ASCII 按键　输入字符"},
    {"Files", "文件"},
    {"Ctrl+N        Create file", "Ctrl+N　新建文件"},
    {"Ctrl+E        Extend size", "Ctrl+E　扩展文件"},
    {"Ctrl+O        Open (Browse/Path)", "Ctrl+O　打开（浏览/路径）"},
    {"Ctrl+S        Save", "Ctrl+S　保存"},
    {"Ctrl+Shift+S  Save As", "Ctrl+Shift+S　另存为"},
    {"Ctrl+R        Reload", "Ctrl+R　重新载入"},
    {"Ctrl+G        Go To offset", "Ctrl+G　跳转到偏移"},
    {"Menu          Help / About / File associations", "Menu　帮助/关于/文件关联"},
    {"Esc           Cancel / Exit", "Esc　取消/退出"},
};

static const char *const about_lines[][2] = {
    {"nHex", "nHex"},
    {"Native byte-oriented hex editor", "原生十六进制编辑器"},
    {"", ""},
    {"TI-Nspire CX / CX II", "TI-Nspire CX / CX II"},
    {"Built for Ndless", "基于 Ndless"},
    {"Version " NKITS_VERSION, "版本 " NKITS_VERSION},
    {NKITS_STAGE, NKITS_STAGE},
    {"Commit " NKITS_COMMIT, "提交 " NKITS_COMMIT},
    {"", ""},
    {"Copyright (c) 2026 Ziyang-Bai.", "版权所有 (c) 2026 Ziyang-Bai."},
    {"GNU GPL v3 licensed.", "采用 GNU GPL v3 许可。"},
    {"No warranty; see LICENSE.", "不提供担保；详见 LICENSE。"},
};

enum {
    HELP_PAGES = (sizeof(help_lines) / sizeof(help_lines[0]) + UI_VISIBLE_ROWS - 1) / UI_VISIBLE_ROWS,
    ABOUT_PAGES = (sizeof(about_lines) / sizeof(about_lines[0]) + UI_VISIBLE_ROWS - 1) / UI_VISIBLE_ROWS,
    INFORMATION_PAGES = HELP_PAGES + ABOUT_PAGES
};

static void draw_information_page(unsigned page) {
    bool about = page >= HELP_PAGES;
    const char *const (*lines)[2] = about ? about_lines : help_lines;
    size_t count = about ? sizeof(about_lines) / sizeof(about_lines[0])
                         : sizeof(help_lines) / sizeof(help_lines[0]);
    size_t index, start = (about ? page - HELP_PAGES : page) * UI_VISIBLE_ROWS;
    char title[64];
    snprintf(title, sizeof(title), "%s  %u/%u",
             about ? L("About nHex", "关于 nHex") : L("nHex Help", "nHex 帮助"),
             page + 1, INFORMATION_PAGES);
    begin_screen(title);
    for (index = start; index < count && index < start + UI_VISIBLE_ROWS; ++index)
        ui_draw_row_text(graphics, L(lines[index][0], lines[index][1]), 10,
                         UI_LIST_Y + (int)(index - start) * UI_ROW_HEIGHT,
                         300, Regular9, theme->fg);
    finish_screen(L("Left/Right pages  Enter/Esc back", "左右 翻页　Enter/Esc 返回"));
}

static void show_information_pages(Ui *ui, bool about) {
    unsigned page = about ? HELP_PAGES : 0;
    if (!ui || !ui->initialized) {
        return;
    }
    wait_no_key_pressed();
    for (;;) {
        int direction;
        draw_information_page(page);
        direction = wait_information_key();
        wait_no_key_pressed();
        if (direction == 0) {
            return;
        }
        page = (page + (direction < 0 ? INFORMATION_PAGES - 1 : 1)) % INFORMATION_PAGES;
    }
}

void ui_show_menu(Ui *ui) {
    unsigned selected = 0;
    const char *items[] = {L("Help", "帮助"), L("About", "关于"), L("File associations", "文件关联"), L("Cancel", "取消")};
    if (!ui || !ui->initialized) return;
    wait_no_key_pressed();
    for (;;) {
        int choice = ui_menu(&canvas, L("nHex - Information", "nHex - 信息"), items, 4, selected);
        if (choice < 0 || choice == 3) return;
        selected = (unsigned)choice;
        if (choice == 2) association_show("bin");
        else show_information_pages(ui, choice == 1);
    }
}
