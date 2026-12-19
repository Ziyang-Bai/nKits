#include "ui.h"
#include "menu.h"
#include "ime_ui.h"
#include "common/browser.h"
#include "common/editor_keys.h"
#include "common/editor_symbols.h"
#include "common/input_symbols.h"

#include <libndls.h>
#include <stdio.h>
#include <string.h>

#define L(en, zh, fr) ui_text(en, zh, fr)

UiCanvas editor_canvas;
static Gc graphics;
static const UiTheme *theme = &ui_themes[0];

#ifdef NEDIT_LEGACY
static const int row_height = NIO_CHAR_HEIGHT + 2;
#else
#define EDITOR_FONT Regular11
static int digit_width, row_height, text_x;
static int ascii_widths[95];

static void character_text(uint32_t value, uint16_t text[3]) {
    text[0] = text[1] = text[2] = 0;
    if (value == '\r') return;
    if (value == '\t') value = ' ';
    if (value > 0xffff) {
        uint32_t pair = value - 0x10000;
        text[0] = 0xd800 | (pair >> 10);
        text[1] = 0xdc00 | (pair & 0x3ff);
    } else text[0] = editor_glyph(value);
}

static int character_width(const uint16_t text[3]) {
    if (!text[0]) return 0;
    if (!text[1] && text[0] >= 32 && text[0] <= 126) return ascii_widths[text[0] - 32];
    return gui_gc_getStringWidth(graphics, EDITOR_FONT, (char *)text, 0, text[1] ? 2 : 1);
}

static void draw_editor_text(const uint16_t *text, int x, int y, int rgb) {
    gui_gc_setFont(graphics, EDITOR_FONT);
    gui_gc_setColorRGB(graphics, (rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255);
    /* Reserve three descender pixels and one inter-line pixel below the baseline. */
    gui_gc_drawString(graphics, (char *)text, x, y + row_height - 4,
                      GC_SM_BASELINE | GC_SM_NORMAL);
}

static void draw_editor_run(uint16_t *text, int units, int x, int y, int width, bool selected) {
    if (selected) ui_fill(graphics, x, y, width, row_height, theme->accent);
    text[units] = 0;
    draw_editor_text(text, x, y, selected ? theme->bg : theme->fg);
}

static void draw_editor_row(Editor *editor, size_t line_offset, size_t line_number,
                            size_t cursor_line, size_t left_x, int cursor_x, int y) {
    size_t line_end = editor_line_end(editor, line_offset);
    size_t offset = line_offset, pixels = 0;
    int width = UI_WIDTH - text_x - 4;
    bool active = cursor_line == line_offset;
    int background = active ? theme->highlight_bg : theme->bg;
    char number[24];
    uint16_t line[UI_LINE_UNITS];
    int units = 0, line_x = text_x, line_width = 0;
    bool selected = false;

    ui_fill(graphics, text_x, y, UI_WIDTH - text_x, row_height, background);
    if (active) ui_fill(graphics, 0, y, text_x - 4, row_height, theme->highlight_bg);
    snprintf(number, sizeof(number), "%lu", (unsigned long)line_number);
    ui_utf8_to_u16(number, line, UI_LINE_UNITS);
    draw_editor_text(line, text_x - 8 - (int)strlen(number) * digit_width,
                     y, active ? theme->accent : theme->muted);
    gui_gc_clipRect(graphics, text_x, y, width, row_height, GC_CRO_SET);
    while (offset <= line_end && pixels < left_x + (size_t)width) {
        uint32_t value = ' ';
        uint16_t text[3];
        int advance;
        size_t length = offset < line_end ? editor_character_at(editor, offset, &value) : 1;
        character_text(value, text);
        advance = character_width(text);
        if (text[0] && pixels + advance > left_x) {
            bool highlight = editor_selected(editor, offset);
            int count = text[1] ? 2 : 1;
            uint16_t latin = full_width_latin(text[0]);
            if (offset == line_end && !highlight) break;
            if (units && (latin || highlight != selected || units + count >= UI_LINE_UNITS)) {
                draw_editor_run(line, units, line_x, y, line_width, selected);
                units = 0;
            }
            if (!units) {
                line_x = pixels >= left_x ? text_x + (int)(pixels - left_x) :
                                            text_x - (int)(left_x - pixels);
                line_width = 0;
                selected = highlight;
            }
            if (latin) {
                if (selected) ui_fill(graphics, line_x, y, advance, row_height, theme->accent);
                text[0] = latin;
                draw_editor_text(text, line_x + (advance - character_width(text)) / 2, y,
                                 selected ? theme->bg : theme->fg);
            } else {
                line[units++] = text[0];
                if (text[1]) line[units++] = text[1];
                line_width += advance;
            }
        }
        offset += length;
        pixels += advance;
    }
    if (units) draw_editor_run(line, units, line_x, y, line_width, selected);
    if (active) ui_fill(graphics, cursor_x, y + 1, 1, row_height - 2,
                        editor_selected(editor, editor->cursor_offset) ? theme->bg : theme->accent);
    gui_gc_clipRect(graphics, 0, 0, UI_WIDTH, UI_HEIGHT, GC_CRO_SET);
}
#endif

bool ui_init(Ui *ui) {
    if (!ui) return false;
    ui_language_init();
    if (!ui_canvas_open(&editor_canvas)) return false;
    graphics = editor_canvas.gc;
#ifndef NEDIT_LEGACY
    ui_canvas_begin(&editor_canvas);
    digit_width = 1;
    row_height = ui_line_height(graphics, EDITOR_FONT);
    for (unsigned value = 32; value <= 126; ++value) {
        uint16_t text[2] = {value, 0};
        int width = gui_gc_getStringWidth(graphics, EDITOR_FONT, (char *)text, 0, 1);
        ascii_widths[value - 32] = width;
        if (value >= '0' && value <= '9' && width > digit_width) digit_width = width;
    }
    ui_canvas_end(&editor_canvas);
#endif
    ui->left_x = 0;
    ui->composition = NULL;
    ui->modifiers = 0;
    ui->full_width = false;
    ui->initialized = true;
    return true;
}

void ui_destroy(Ui *ui) {
    if (ui && ui->initialized) {
        ui_canvas_close(&editor_canvas);
        graphics = NULL;
        ui->initialized = false;
    }
}

void ui_draw(Ui *ui, Editor *editor, const char *message,
             bool caps_lock, unsigned modifiers) {
    if (!ui || !ui->initialized || !editor) return;
    TextBuffer *buffer = editor->buffer;
    bool composing = ime_ui_active(ui->composition);
    int body_end = composing ? NEDIT_COMPOSITION_Y : UI_FOOTER_Y;
    editor->visible_rows = (body_end - UI_EDITOR_Y) / row_height;
    editor_ensure_visible(editor);
    size_t cursor_line = editor_line_start(editor, editor->cursor_offset);
    size_t cursor_line_number = editor_line_number(editor);
    size_t line_offset = editor->top_offset, line_number = cursor_line_number;
    for (size_t pos = line_offset; pos < cursor_line; ++pos) {
        uint8_t byte;
        if (text_buffer_get(buffer, pos, &byte) && byte == '\n') --line_number;
    }

    char text[96];
    const char *mode = ui->composition ? L("Pinyin", "拼音", "Pinyin") : L("EN", "英文", "EN");
    snprintf(text, sizeof(text), "%s%s%s%s%s", modifiers & EDITOR_CTRL ? "Ctrl " : "",
             modifiers & EDITOR_SHIFT ? "Shift " : "", caps_lock ? L("CAPS ", "大写 ", "MAJ ") : "",
             mode, ui->full_width ? L(" Full", " 全角", " Plein") : "");
    ui_canvas_begin(&editor_canvas);
    ui_draw_editor_header(graphics, theme, browser_base_name(text_buffer_path(buffer)),
                          text_buffer_modified(buffer), text);
#ifdef NEDIT_LEGACY
    size_t cursor_column = editor_column(editor);
    if (cursor_column < LEGACY_COLUMNS) ui->left_x = 0;
    else if (cursor_column < ui->left_x || cursor_column - ui->left_x >= LEGACY_COLUMNS)
        ui->left_x = cursor_column - LEGACY_COLUMNS + 1;
    ui_fill(graphics, LEGACY_TEXT_X - 3, UI_EDITOR_Y, 1, body_end - UI_EDITOR_Y, 0xdddddd);
#else
    unsigned digits = 2;
    for (size_t number = cursor_line_number + editor->visible_rows; number >= 100; number /= 10)
        ++digits;
    text_x = (int)digits * digit_width + 12;
    int width = UI_WIDTH - text_x - 4;
    size_t cursor_column = 0, cursor_pixels = 0;
    for (size_t offset = cursor_line; offset < editor->cursor_offset; ++cursor_column) {
        uint32_t value;
        uint16_t character[3];
        offset += editor_character_at(editor, offset, &value);
        character_text(value, character);
        cursor_pixels += character_width(character);
    }
    if (cursor_pixels <= (size_t)(width - 2)) ui->left_x = 0;
    else if (cursor_pixels < ui->left_x ||
             cursor_pixels - ui->left_x > (size_t)(width - 2))
        ui->left_x = cursor_pixels - width + 2;
    int cursor_x = text_x + (int)(cursor_pixels - ui->left_x);
    ui_fill(graphics, 0, UI_EDITOR_Y, text_x - 4, body_end - UI_EDITOR_Y, 0xf3f3f3);
    ui_fill(graphics, text_x - 4, UI_EDITOR_Y, 1, body_end - UI_EDITOR_Y, 0xdddddd);
#endif
    for (unsigned row = 0; row < editor->visible_rows; ++row) {
        int y = UI_EDITOR_Y + (int)row * row_height;
#ifdef NEDIT_LEGACY
        legacy_row(ui, editor, line_offset, line_number++, cursor_line, cursor_column, y);
#else
        draw_editor_row(editor, line_offset, line_number++, cursor_line, ui->left_x, cursor_x, y);
#endif
        size_t next = editor_next_line(editor, line_offset);
        if (next == line_offset) break;
        line_offset = next;
    }
    if (composing) {
        ime_ui_draw(graphics, ui->composition);
    } else {
        char info[48];
        snprintf(text, sizeof(text), L("Ln %lu   Col %lu", "行 %lu　列 %lu", "Lig %lu   Col %lu"),
                 (unsigned long)cursor_line_number, (unsigned long)(cursor_column + 1));
        snprintf(info, sizeof(info), "%s   %lu B", text_encoding_name(text_buffer_encoding(buffer)),
                 (unsigned long)text_buffer_size(buffer));
        ui_draw_editor_status(graphics, theme, message && *message ? message : text, info);
    }
    ui_canvas_end(&editor_canvas);
    lcd_blit(ui_canvas_pixels(&editor_canvas), SCR_320x240_565);
}
