#include "ui.h"

#include <libndls.h>
#include <nspireio/nspireio.h>
#include "common/draw.h"
#include "common/editor_keys.h"
#include "common/ui.h"
#include "common/association.h"
#include "common/browser_ui.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef NHEX_LEGACY
#define UI_PROGRAM "nHex-Legacy"
#define ROW_HEIGHT 13
#define ASCII_STEP 9
#else
#define UI_PROGRAM "nHex"
#define ROW_HEIGHT (NIO_CHAR_HEIGHT + 4)
#define ASCII_STEP NIO_CHAR_WIDTH
#endif
#include "information.h"

#define L(en, zh, fr) ui_text(en, zh, fr)
#define ROW_Y 44
#define ASCII_X (UI_WIDTH - 6 - NHEX_BYTES_PER_ROW * ASCII_STEP)

static uint16_t *pixels;
static Gc graphics;
static UiCanvas canvas;
static const UiTheme *theme = &ui_themes[0];

/* Use NspireIO's glyphs on the same RGB565 surface as the native UI. */
void __wrap_nio_vram_pixel_set(unsigned x, unsigned y, unsigned color) {
    pixels[y * UI_WIDTH + x] = color;
}

static uint16_t rgb565(int rgb) {
    return ((rgb >> 8) & 0xf800) | ((rgb >> 5) & 0x07e0) | ((rgb >> 3) & 0x001f);
}

bool ui_init(Ui *ui) {
    if (!ui) return false;
    ui_language_init();
    if (!ui_canvas_open(&canvas)) return false;
    graphics = canvas.gc;
    pixels = ui_canvas_pixels(&canvas);
    ui->initialized = true;
    return true;
}

void ui_destroy(Ui *ui) {
    if (ui && ui->initialized) {
        ui_canvas_close(&canvas);
        graphics = NULL;
        pixels = NULL;
        ui->initialized = false;
    }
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
    editor->visible_rows = (UI_FOOTER_Y - ROW_Y) / ROW_HEIGHT;
    editor_ensure_visible(editor);
    size = file_buffer_size(buffer);
    have_current = size != 0 && editor_current_byte(editor, &current);
    for (high = size ? (size - 1) >> 32 : 0; high; high >>= 4) ++offset_digits;
    int hex_x = (int)offset_digits * NIO_CHAR_WIDTH + 12;
    int hex_step = (ASCII_X - hex_x - 12) / NHEX_BYTES_PER_ROW;
    uint16_t gray = rgb565(0xf3f3f3), muted = rgb565(theme->muted);

    ui_canvas_begin(&canvas);
    bool hex = editor->mode == EDIT_MODE_HEX;
    snprintf(text, sizeof(text), "%s%s%s%s", ui->modifiers & EDITOR_CTRL ? "Ctrl " : "",
             ui->modifiers & EDITOR_SHIFT ? "Shift " : "", ui->caps_lock ? "CAPS " : "",
             hex ? "HEX" : "ASCII");
    ui_draw_editor_header(graphics, theme, browser_base_name(file_buffer_path(buffer)),
                          file_buffer_modified(buffer), text);
    ui_fill(graphics, 0, 25, UI_WIDTH, ROW_Y - 25, 0xf3f3f3);
    ui_fill(graphics, 0, ROW_Y, hex_x - 5, UI_FOOTER_Y - ROW_Y, 0xf3f3f3);
    ui_fill(graphics, hex_x - 5, 25, 1, UI_FOOTER_Y - 25, 0xdddddd);
    ui_fill(graphics, ASCII_X - 4, 25, 1, UI_FOOTER_Y - 25, 0xdddddd);
    if (ui_language() == UI_ENGLISH)
        nio_vram_pixel_puts(4, 31, "OFFSET", gray, muted);
    else
        ui_draw_row_text(graphics, L("OFFSET", "偏移", "DÉCALAGE"), 4, 27, hex_x - 9, SerifRegular7, theme->muted);
    for (row = 0; row < NHEX_BYTES_PER_ROW; ++row) {
        snprintf(text, sizeof(text), "%02X", row);
        nio_vram_pixel_puts(hex_x + (int)row * hex_step + (row >= 4 ? 6 : 0), 31, text, gray, muted);
    }
    nio_vram_pixel_puts(ASCII_X, 31, "ASCII", gray, muted);

    for (row = 0; row < editor->visible_rows; ++row) {
        uint64_t row_offset = editor->top_offset + (uint64_t)row * NHEX_BYTES_PER_ROW;
        int y = ROW_Y + (int)row * ROW_HEIGHT;
        unsigned column;
        if (row_offset >= size) {
            break;
        }
        bool active = editor->cursor_offset / NHEX_BYTES_PER_ROW == row_offset / NHEX_BYTES_PER_ROW;
        int background = active ? 0xeff6ff : theme->bg;
        if (active) {
            ui_fill(graphics, hex_x - 4, y, ASCII_X - hex_x, ROW_HEIGHT, background);
            ui_fill(graphics, ASCII_X - 3, y, UI_WIDTH - ASCII_X + 3, ROW_HEIGHT, background);
        }
        snprintf(text, sizeof(text), "%0*llX", (int)offset_digits, (unsigned long long)row_offset);
        nio_vram_pixel_puts(4, y + 1, text, gray, active ? rgb565(theme->accent) : muted);

        for (column = 0; column < NHEX_BYTES_PER_ROW; ++column) {
            uint64_t offset = row_offset + column;
            uint8_t value;
            if (offset >= size || !file_buffer_read(buffer, offset, &value)) break;
            int x = hex_x + (int)column * hex_step + (column >= 4 ? 6 : 0);
            int ascii_x = ASCII_X + (int)column * ASCII_STEP;
            bool cursor = offset == editor->cursor_offset;
            int hex_bg = background, ascii_bg = background;
            if (cursor) {
                hex_bg = hex ? theme->accent : theme->highlight_bg;
                ascii_bg = hex ? theme->highlight_bg : theme->accent;
                ui_fill(graphics, x, y, 2 * NIO_CHAR_WIDTH, ROW_HEIGHT, hex_bg);
                ui_fill(graphics, ascii_x, y, NIO_CHAR_WIDTH, ROW_HEIGHT, ascii_bg);
                int caret = hex ? x + (editor->high_nibble ? 0 : NIO_CHAR_WIDTH) : ascii_x;
                ui_fill(graphics, caret, y + ROW_HEIGHT - 2, NIO_CHAR_WIDTH, 2, theme->bg);
            }
            snprintf(text, sizeof(text), "%02X", value);
            nio_vram_pixel_puts(x, y + 1, text, rgb565(hex_bg),
                                rgb565(cursor && hex ? theme->bg : theme->fg));
            char ascii[2] = {value >= 0x20 && value <= 0x7e ? (char)value : '.', 0};
            nio_vram_pixel_puts(ascii_x, y + 1, ascii, rgb565(ascii_bg),
                                rgb565(cursor && !hex ? theme->bg : theme->fg));
        }
    }
    if (have_current)
        snprintf(text, sizeof(text), "0x%08llX    %02X", (unsigned long long)editor->cursor_offset, current);
    else strcpy(text, "--");
    snprintf(size_text, sizeof(size_text), "%llu B", (unsigned long long)size);
    ui_draw_editor_status(graphics, theme, message && *message ? message : text, size_text);
    ui_canvas_end(&canvas);
    lcd_blit(pixels, SCR_320x240_565);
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
    const char *open = L("Open file", "打开文件", "Ouvrir un fichier");
    const char *items[] = {
        L("Browse files", "浏览文件", "Parcourir les fichiers"),
        L("Enter path", "输入路径", "Saisir un chemin"),
        L("Create file", "新建文件", "Créer un fichier"),
        L("Help", "帮助", "Aide"),
        L("About " UI_PROGRAM, "关于 " UI_PROGRAM, "À propos de " UI_PROGRAM),
        L("File associations", "文件关联", "Associations de fichiers"),
        L("Exit " UI_PROGRAM, "退出 " UI_PROGRAM, "Quitter " UI_PROGRAM)
    };
    unsigned selected = 0;
    if (create) *create = false;
    if (!ui || !ui->initialized) return NULL;
    if (!home) items[3] = L("Cancel", "取消", "Annuler");
    for (;;) {
        int choice = ui_menu(&canvas, home ? UI_PROGRAM : open, items,
                             home ? sizeof(items) / sizeof(items[0]) : 4, selected);
        if (choice < 0 || (!home && choice == 3)) return NULL;
        selected = (unsigned)choice;
        char *path = NULL;
        if (choice == 0) path = browser_choose_file(&canvas, initial_path, NHEX_PATH_MAX);
        else if (choice == 1) {
            path = ui_prompt(open, L("File path", "文件路径", "Chemin du fichier"),
                             initial_path && initial_path[0] ? initial_path : get_documents_dir());
        } else if (choice == 2) {
            char suggested[NHEX_PATH_MAX];
            snprintf(suggested, sizeof(suggested), "%s/new.bin", get_documents_dir());
            path = ui_prompt(items[2], L("New file path", "新文件路径", "Chemin du nouveau fichier"), suggested);
            if (path && create) *create = true;
        } else if (choice == 3 || choice == 4) show_information_pages(ui, choice == 4);
        else if (choice == 5) association_show("bin");
        else return NULL;
        if (path) return path;
    }
}

InputAction ui_show_menu(Ui *ui) {
    const char *items[] = {
        L("Save   Ctrl+S", "保存　Ctrl+S", "Enregistrer   Ctrl+S"),
        L("File...", "文件…", "Fichier…"),
        L("Go to offset   Ctrl+G", "跳转到偏移　Ctrl+G", "Aller au décalage   Ctrl+G"),
        L("HEX / ASCII   Tab", "切换 HEX / ASCII　Tab", "HEX / ASCII   Tab"),
        L("Help", "帮助", "Aide"), L("About", "关于", "À propos"),
        L("Close file   Esc", "关闭文件　Esc", "Fermer le fichier   Esc")
    };
    const char *files[] = {
        L("Open   Ctrl+O", "打开　Ctrl+O", "Ouvrir   Ctrl+O"),
        L("New   Ctrl+N", "新建　Ctrl+N", "Nouveau   Ctrl+N"),
        L("Save As   Ctrl+Shift+S", "另存为　Ctrl+Shift+S", "Enregistrer sous   Ctrl+Maj+S"),
        L("Reload   Ctrl+R", "重新载入　Ctrl+R", "Recharger   Ctrl+R"),
        L("Extend file   Ctrl+E", "扩展文件　Ctrl+E", "Agrandir le fichier   Ctrl+E"),
        L("File associations", "文件关联", "Associations de fichiers")
    };
    static unsigned selected, file;
    if (!ui || !ui->initialized) return INPUT_NONE;
    for (;;) {
        int choice = ui_menu(&canvas, UI_PROGRAM, items, sizeof(items) / sizeof(items[0]), selected);
        if (choice < 0) return INPUT_NONE;
        selected = (unsigned)choice;
        switch (choice) {
            case 0: return INPUT_SAVE;
            case 1:
                for (;;) {
                    int action = ui_menu(&canvas, items[1], files, sizeof(files) / sizeof(files[0]), file);
                    if (action < 0) break;
                    file = (unsigned)action;
                    switch (action) {
                        case 0: return INPUT_OPEN;
                        case 1: return INPUT_NEW;
                        case 2: return INPUT_SAVE_AS;
                        case 3: return INPUT_RELOAD;
                        case 4: return INPUT_EXTEND;
                        case 5: association_show("bin"); break;
                    }
                }
                break;
            case 2: return INPUT_GOTO;
            case 3: return INPUT_TOGGLE_MODE;
            case 4: case 5: show_information_pages(ui, choice == 5); break;
            case 6: return INPUT_EXIT;
        }
    }
}
