#include "ui.h"
#include "common/ui.h"
#include "common/association.h"
#include "common/browser_ui.h"

#include <libndls.h>
#include <nspireio/nspireio.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define UI_PROGRAM "nHex-Legacy"
#include "information.h"

#define L(en, zh, fr) ui_text(en, zh, fr)

#define ROW_Y 43
#define ROW_HEIGHT 13
#define OFFSET_X 2
#define HEX_X 56
#define HEX_STEP 22
#define ASCII_X 239
#define ASCII_STEP 9

static UiCanvas label_canvas;
static const char *frame_title, *frame_status, *frame_footer;

void __real_lcd_blit(void *buffer, scr_type_t buffer_type);

void __wrap_lcd_blit(void *buffer, scr_type_t buffer_type) {
    Gc gc = label_canvas.gc;
    const UiTheme *theme = &ui_themes[0];
    if (!frame_title || buffer_type != SCR_320x240_565) {
        __real_lcd_blit(buffer, buffer_type);
        return;
    }
    ui_canvas_begin(&label_canvas);
    memcpy(ui_canvas_pixels(&label_canvas), buffer,
           SCREEN_WIDTH * SCREEN_HEIGHT * sizeof(uint16_t));
    ui_fill(gc, 0, 0, SCREEN_WIDTH, 26, theme->bg);
    ui_fill(gc, 0, 28, HEX_X - 2, 14, theme->bg);
    ui_fill(gc, 0, 216, SCREEN_WIDTH, 24, theme->bg);
    ui_draw_text_clipped(gc, frame_title, 2, 0, 316, Regular9, theme->fg);
    ui_draw_text_clipped(gc, frame_status, 2, 13, 316, Regular9, theme->muted);
    ui_draw_text_clipped(gc, L("OFFSET", "偏移", "DÉCALAGE"), OFFSET_X, 28, HEX_X - 2, Regular9, theme->muted);
    ui_draw_text_clipped(gc, frame_footer, 2, 220, 316, Regular9, theme->muted);
    ui_canvas_end(&label_canvas);
    __real_lcd_blit(ui_canvas_pixels(&label_canvas), SCR_320x240_565);
}

static void draw_text(int x, int y, const char *text, int background, int foreground) {
    nio_vram_pixel_puts(x, y, text, background, foreground);
}

bool ui_init(Ui *ui) {
    if (!ui) return false;
    ui_language_init();
    ui->initialized = false;
    if (!nio_scrbuf_init()) {
        return false;
    }
    ui->initialized = true;
    nio_scrbuf_clear();
    nio_vram_draw();
    return true;
}

void ui_destroy(Ui *ui) {
    if (ui && ui->initialized) {
        ui_canvas_close(&label_canvas);
        frame_title = NULL;
        nio_scrbuf_free();
        ui->initialized = false;
    }
}

static void draw_nibble_indicator(Editor *editor, int y, unsigned column) {
    int x;
    if (editor->mode != EDIT_MODE_HEX) {
        return;
    }
    x = HEX_X + (int)column * HEX_STEP + (editor->high_nibble ? 0 : 6);
    nio_vram_fill((unsigned)x, (unsigned)(y + 8), 5, 2, NIO_COLOR_LIGHTYELLOW);
}

void ui_draw(Ui *ui, Editor *editor, const char *message) {
    FileBuffer *buffer;
    uint64_t size;
    uint8_t current = 0;
    bool have_current;
    char text[128], title[128], status[128], footer[128];
    unsigned row;

    if (!ui || !ui->initialized || !editor) {
        return;
    }
    editor->visible_rows = (215 - ROW_Y) / ROW_HEIGHT;
    editor_ensure_visible(editor);
    buffer = editor->buffer;
    size = file_buffer_size(buffer);
    have_current = size != 0 && editor_current_byte(editor, &current);

    nio_vram_fill(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, NIO_COLOR_WHITE);

    snprintf(text, sizeof(text), "nHex-Legacy%s - %.27s", ui->caps_lock ? " CAPS" : "",
             browser_base_name(file_buffer_path(buffer)));
    draw_text(2, 1, text, NIO_COLOR_WHITE, NIO_COLOR_BLACK);
    if (file_buffer_modified(buffer)) {
        draw_text(290, 1, "MOD", NIO_COLOR_WHITE, NIO_COLOR_LIGHTRED);
    }

    if (have_current) {
        snprintf(text, sizeof(text), "Size:%llu Off:%08llX Byte:%02X %s %s",
                 (unsigned long long)size,
                 (unsigned long long)editor->cursor_offset,
                 current,
                 editor->mode == EDIT_MODE_HEX ? "HEX" : "ASCII",
                 editor->mode == EDIT_MODE_HEX ? (editor->high_nibble ? "HIGH" : "LOW") : "");
    } else {
        snprintf(text, sizeof(text), "Size:%llu Off:%08llX Byte:-- %s %s",
                 (unsigned long long)size,
                 (unsigned long long)editor->cursor_offset,
                 editor->mode == EDIT_MODE_HEX ? "HEX" : "ASCII",
                 editor->mode == EDIT_MODE_HEX ? (editor->high_nibble ? "HIGH" : "LOW") : "");
    }
    draw_text(2, 13, text, NIO_COLOR_WHITE, NIO_COLOR_LIGHTBLACK);

    nio_vram_fill(0, 26, SCREEN_WIDTH, 1, NIO_COLOR_GRAY);
    draw_text(OFFSET_X, 30, "OFFSET", NIO_COLOR_WHITE, NIO_COLOR_LIGHTBLACK);
    for (row = 0; row < NHEX_BYTES_PER_ROW; ++row) {
        snprintf(text, sizeof(text), "%X", row);
        draw_text(HEX_X + (int)row * HEX_STEP + 3, 30, text,
                  NIO_COLOR_WHITE, NIO_COLOR_LIGHTBLACK);
    }
    draw_text(ASCII_X, 30, "ASCII", NIO_COLOR_WHITE, NIO_COLOR_LIGHTBLACK);

    for (row = 0; row < editor->visible_rows; ++row) {
        uint64_t row_offset = editor->top_offset + (uint64_t)row * NHEX_BYTES_PER_ROW;
        int y = ROW_Y + (int)row * ROW_HEIGHT;
        unsigned column;
        if (row_offset >= size) {
            break;
        }
        snprintf(text, sizeof(text), "%08llX", (unsigned long long)row_offset);
        draw_text(OFFSET_X, y, text, NIO_COLOR_WHITE, NIO_COLOR_LIGHTBLACK);

        for (column = 0; column < NHEX_BYTES_PER_ROW; ++column) {
            uint64_t offset = row_offset + column;
            uint8_t value;
            char ascii[2];
            bool cursor;
            int hex_background = NIO_COLOR_WHITE;
            int hex_foreground = NIO_COLOR_BLACK;
            int ascii_background = NIO_COLOR_WHITE;
            int ascii_foreground = NIO_COLOR_BLACK;

            if (offset >= size || !file_buffer_read(buffer, offset, &value)) {
                break;
            }
            cursor = offset == editor->cursor_offset;
            if (cursor) {
                if (editor->mode == EDIT_MODE_HEX) {
                    hex_background = NIO_COLOR_BLUE;
                    hex_foreground = NIO_COLOR_WHITE;
                    ascii_background = NIO_COLOR_GRAY;
                } else {
                    ascii_background = NIO_COLOR_BLUE;
                    ascii_foreground = NIO_COLOR_WHITE;
                    hex_background = NIO_COLOR_GRAY;
                }
            }

            snprintf(text, sizeof(text), "%02X", value);
            draw_text(HEX_X + (int)column * HEX_STEP, y, text,
                      hex_background, hex_foreground);
            ascii[0] = value >= 0x20 && value <= 0x7e ? (char)value : '.';
            ascii[1] = '\0';
            draw_text(ASCII_X + (int)column * ASCII_STEP, y, ascii,
                      ascii_background, ascii_foreground);
            if (cursor) {
                draw_nibble_indicator(editor, y, column);
            }
        }
    }

    nio_vram_fill(0, 215, SCREEN_WIDTH, 1, NIO_COLOR_GRAY);
    if (message && message[0]) {
        snprintf(text, sizeof(text), "%.52s", message);
        draw_text(2, 220, text, NIO_COLOR_WHITE, NIO_COLOR_BLUE);
    } else {
        draw_text(2, 220, "Tab mode Ctrl+S save Ctrl+O open",
                  NIO_COLOR_WHITE, NIO_COLOR_LIGHTBLACK);
    }
    if (ui_language() != UI_ENGLISH &&
        (label_canvas.gc || ui_canvas_open(&label_canvas))) {
        snprintf(title, sizeof(title), "nHex-Legacy%s - %.27s%s", ui->caps_lock ? " CAPS" : "", browser_base_name(file_buffer_path(buffer)),
                 file_buffer_modified(buffer) ? L(" MOD", " 已修改", " MOD") : "");
        if (have_current) snprintf(text, sizeof(text), "%02X", current);
        else strcpy(text, "--");
        snprintf(status, sizeof(status), L("Size:%llu Off:%08llX Byte:%s %s %s", "大小:%llu 偏移:%08llX 字节:%s %s %s", "Taille:%llu Pos:%08llX Octet:%s %s %s"),
                 (unsigned long long)size, (unsigned long long)editor->cursor_offset,
                 text,
                 editor->mode == EDIT_MODE_HEX ? "HEX" : "ASCII",
                 editor->mode == EDIT_MODE_HEX ? (editor->high_nibble ? L("HIGH", "高位", "HAUT") : L("LOW", "低位", "BAS")) : "");
        snprintf(footer, sizeof(footer), "%s", message && message[0] ? message :
                 L("Tab mode  Ctrl+S save  Ctrl+O open", "Tab 模式　Ctrl+S 保存　Ctrl+O 打开", "Tab mode  Ctrl+S enregistrer  Ctrl+O ouvrir"));
        frame_title = title; frame_status = status; frame_footer = footer;
    }
    nio_vram_draw();
    frame_title = NULL;
}

int ui_confirm_save(Ui *ui) {
    UiCanvas canvas;
    int choice;
    const char *options[] = {L("1  Save", "1  保存", "1  Enregistrer"), L("2  Discard changes", "2  放弃更改", "2  Abandonner les modifications"), L("3  Cancel", "3  取消", "3  Annuler")};
    if (!ui || !ui->initialized) return 3;
    ui_canvas_close(&label_canvas);
    if (!ui_canvas_open(&canvas)) return 3;
    choice = ui_menu(&canvas, L("Save changes?", "保存更改？", "Enregistrer les modifications ?"), options, 3, 0);
    ui_canvas_close(&canvas);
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
        L("Browse files", "浏览文件", "Parcourir les fichiers"), L("Enter path", "输入路径", "Saisir un chemin"), L("Create file", "新建文件", "Créer un fichier"), L("Help", "帮助", "Aide"), L("About nHex-Legacy", "关于 nHex-Legacy", "À propos de nHex-Legacy"),
        L("File associations", "文件关联", "Associations de fichiers"), home ? L("Exit nHex-Legacy", "退出 nHex-Legacy", "Quitter nHex-Legacy") : L("Cancel", "取消", "Annuler")
    };
    UiCanvas canvas;
    unsigned selected = 0;
    if (create) *create = false;
    if (!ui || !ui->initialized) return NULL;
    ui_canvas_close(&label_canvas);
    for (;;) {
        char *path = NULL;
        int action;
        if (!ui_canvas_open(&canvas)) return NULL;
        action = ui_menu(&canvas, home ? UI_PROGRAM : L("nHex-Legacy - Open", "nHex-Legacy - 打开", "nHex-Legacy - Ouvrir"), items, sizeof(items) / sizeof(items[0]), selected);
        if (action == 0) path = browser_choose_file(&canvas, initial_path, NHEX_PATH_MAX);
        ui_canvas_close(&canvas);
        if (action < 0) return NULL;
        selected = (unsigned)action++;
        if (action == 1) {
            if (path) return path;
        } else if (action == 2) {
            path = ui_prompt(L("nHex-Legacy - Open", "nHex-Legacy - 打开", "nHex-Legacy - Ouvrir"), L("File path", "文件路径", "Chemin du fichier"),
                             initial_path && initial_path[0] ? initial_path : get_documents_dir());
            if (path) return path;
        } else if (action == 3) {
            char suggested[NHEX_PATH_MAX];
            snprintf(suggested, sizeof(suggested), "%s/new.bin", get_documents_dir());
            path = ui_prompt(L("nHex-Legacy - New File", "nHex-Legacy - 新建文件", "nHex-Legacy - Nouveau fichier"), L("New file path", "新文件路径", "Chemin du nouveau fichier"), suggested);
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
    UiCanvas canvas;
    unsigned selected = 0;
    const char *items[] = {L("Help", "帮助", "Aide"), L("About", "关于", "À propos"), L("File associations", "文件关联", "Associations de fichiers"), L("Cancel", "取消", "Annuler")};
    if (!ui || !ui->initialized) return;
    ui_canvas_close(&label_canvas);
    for (;;) {
        int choice;
        if (!ui_canvas_open(&canvas)) return;
        choice = ui_menu(&canvas, L("nHex-Legacy - Information", "nHex-Legacy - 信息", "nHex-Legacy - Informations"), items, 4, selected);
        ui_canvas_close(&canvas);
        if (choice < 0 || choice == 3) return;
        selected = (unsigned)choice;
        if (choice == 2) association_show("bin");
        else show_information_pages(ui, choice == 1);
    }
}

