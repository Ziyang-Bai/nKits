#include "ui.h"

#include <libndls.h>
#include "common/draw.h"
#include "common/ui.h"
#include "common/association.h"
#include "common/browser_ui.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define UI_PROGRAM "nHex"
#include "information.h"

#define L(en, zh, fr) ui_text(en, zh, fr)

#define GRID_FONT SerifRegular7
#define ROW_Y 45
static int row_height;
static int digit_width, ascii_width;
static int hex_x, hex_step, ascii_x;
static Gc graphics;
static UiCanvas canvas;
static const UiTheme *theme = &ui_themes[0];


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
    snprintf(text, sizeof(text), "%s%s", editor->mode == EDIT_MODE_ASCII ?
             "ASCII" : (editor->high_nibble ? L("HEX:H", "HEX:高", "HEX:H") : L("HEX:L", "HEX:低", "HEX:B")),
             ui->caps_lock ? " CAPS" : "");
    ui_draw_editor_header(graphics, theme, "nHex", browser_base_name(file_buffer_path(buffer)),
                          file_buffer_modified(buffer), text);
    ui_fill(graphics, 0, 25, UI_WIDTH, ROW_Y - 25, 0xf3f3f3);
    ui_fill(graphics, 0, ROW_Y, hex_x - 5, UI_EDITOR_STATUS_Y - ROW_Y, 0xf3f3f3);
    ui_fill(graphics, hex_x - 5, 25, 1, UI_EDITOR_STATUS_Y - 25, 0xdddddd);
    ui_fill(graphics, ascii_x - 4, 25, 1, UI_EDITOR_STATUS_Y - 25, 0xdddddd);
    ui_draw_row_text(graphics, L("OFFSET", "偏移", "DÉCALAGE"), 4, UI_LIST_Y, hex_x - 9, GRID_FONT, theme->muted);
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

    finish_screen(message && message[0] ? message : L("Tab mode  Ctrl+S save  Ctrl+O open", "Tab 模式　Ctrl+S 保存　Ctrl+O 打开", "Tab mode  Ctrl+S enregistrer  Ctrl+O ouvrir"));
}

int ui_confirm_save(Ui *ui) {
    const char *items[] = {L("Save", "保存", "Enregistrer"), L("Discard changes", "放弃更改", "Abandonner les modifications"), L("Cancel", "取消", "Annuler")};
    int choice;
    if (!ui || !ui->initialized) return 3;
    choice = ui_menu(&canvas, L("nHex - Save changes?", "nHex - 保存更改？", "nHex - Enregistrer les modifications ?"), items, 3, 0);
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




char *ui_choose_file(Ui *ui, const char *initial_path, bool *create, bool home) {
    const char *items[] = {
        L("Browse files", "浏览文件", "Parcourir les fichiers"), L("Enter path", "输入路径", "Saisir un chemin"), L("Create file", "新建文件", "Créer un fichier"), L("Help", "帮助", "Aide"), L("About nHex", "关于 nHex", "À propos de nHex"),
        L("File associations", "文件关联", "Associations de fichiers"), home ? L("Exit nHex", "退出 nHex", "Quitter nHex") : L("Cancel", "取消", "Annuler")
    };
    unsigned selected = 0;
    if (create) *create = false;
    if (!ui || !ui->initialized) return NULL;
    for (;;) {
        char *path;
        int action;
        action = ui_menu(&canvas, home ? UI_PROGRAM : L("nHex - Open", "nHex - 打开", "nHex - Ouvrir"), items, sizeof(items) / sizeof(items[0]), selected);
        if (action < 0) return NULL;
        selected = (unsigned)action++;
        if (action == 1) {
            path = browser_choose_file(&canvas, initial_path, NHEX_PATH_MAX);
            if (path) return path;
        } else if (action == 2) {
            path = ui_prompt(L("nHex - Open", "nHex - 打开", "nHex - Ouvrir"), L("File path", "文件路径", "Chemin du fichier"),
                             initial_path && initial_path[0] ? initial_path : get_documents_dir());
            if (path) return path;
        } else if (action == 3) {
            char suggested[NHEX_PATH_MAX];
            snprintf(suggested, sizeof(suggested), "%s/new.bin", get_documents_dir());
            path = ui_prompt(L("nHex - New File", "nHex - 新建文件", "nHex - Nouveau fichier"), L("New file path", "新文件路径", "Chemin du nouveau fichier"), suggested);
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


void ui_show_menu(Ui *ui) {
    unsigned selected = 0;
    const char *items[] = {L("Help", "帮助", "Aide"), L("About", "关于", "À propos"), L("File associations", "文件关联", "Associations de fichiers"), L("Cancel", "取消", "Annuler")};
    if (!ui || !ui->initialized) return;
    for (;;) {
        int choice = ui_menu(&canvas, L("nHex - Information", "nHex - 信息", "nHex - Informations"), items, 4, selected);
        if (choice < 0 || choice == 3) return;
        selected = (unsigned)choice;
        if (choice == 2) association_show("bin");
        else show_information_pages(ui, choice == 1);
    }
}
