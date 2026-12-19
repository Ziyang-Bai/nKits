#include "menu.h"

#include <stdio.h>
#include <string.h>

enum { PAPER = 0xffff, INK = 0, SELECTION = 0x73ae, CARET = 0x02d7 };
static uint16_t *pixels;

void __wrap_nio_vram_pixel_set(unsigned x, unsigned y, unsigned color) {
    pixels[y * UI_WIDTH + x] = color;
}

typedef struct {
    uint32_t value;
    uint8_t rows[7];
} Symbol;

static const Symbol symbols[] = {
    {0x03b1, {0,0,13,18,18,18,13}},
    {0x03b2, {12,18,18,28,18,18,28}},
    {0x03b3, {0,0,17,17,10,4,4}},
    {0x03b4, {6,8,4,14,17,17,14}},
    {0x03b5, {0,0,14,16,12,16,14}},
    {0x03b6, {31,2,4,8,16,14,2}},
    {0x03b7, {0,0,22,25,17,1,1}},
    {0x03b8, {14,17,17,31,17,17,14}},
    {0x03b9, {0,4,0,4,4,4,6}},
    {0x03ba, {0,0,18,20,24,20,18}},
    {0x03bb, {16,8,8,12,10,18,17}},
    {0x03bc, {0,0,18,18,18,29,16}},
    {0x03bd, {0,0,17,17,18,20,8}},
    {0x03be, {14,16,14,8,14,1,14}},
    {0x03bf, {0,0,14,17,17,17,14}},
    {0x03c0, {0,0,31,10,10,10,11}},
    {0x03c1, {0,14,17,17,30,16,16}},
    {0x03c3, {0,0,15,18,17,17,14}},
    {0x03c4, {0,0,31,4,4,4,3}},
    {0x03c5, {0,0,17,17,17,17,14}},
    {0x03c6, {4,4,14,21,21,14,4}},
    {0x03c7, {0,17,10,4,10,17,0}},
    {0x03c8, {4,21,21,21,14,4,4}},
    {0x03c9, {0,0,17,17,21,21,10}},
    {0x0393, {31,16,16,16,16,16,16}},
    {0x0394, {4,4,10,10,17,17,31}},
    {0x0398, {14,17,17,21,17,17,14}},
    {0x039b, {4,4,10,10,17,17,17}},
    {0x039e, {31,0,0,14,0,0,31}},
    {0x03a0, {31,17,17,17,17,17,17}},
    {0x03a3, {31,16,8,4,8,16,31}},
    {0x03a6, {4,14,21,21,21,14,4}},
    {0x03a8, {21,21,21,14,4,4,4}},
    {0x03a9, {14,17,17,17,10,10,27}},
    {0x00b0, {6,9,9,6,0,0,0}},
    {0x00b1, {0,4,4,31,4,0,31}},
    {0x00b2, {12,2,4,8,14,0,0}},
    {0x00b3, {12,2,4,2,12,0,0}},
    {0x00d7, {0,17,10,4,10,17,0}},
    {0x00f7, {0,4,0,31,0,4,0}},
    {0x221a, {0,7,4,4,20,12,4}},
    {0x221e, {0,0,10,21,21,10,0}},
    {0x2264, {2,4,8,16,8,4,31}},
    {0x2265, {8,4,2,1,2,4,31}},
    {0x2260, {0,2,31,4,31,8,0}},
    {0x2248, {0,9,22,0,9,22,0}},
    {0x222b, {6,8,8,8,8,8,16}},
    {0x2202, {12,2,1,15,17,17,14}},
    {0x2207, {31,17,17,10,10,4,4}},
    {0x2211, {31,16,8,4,8,16,31}},
    {0x220f, {31,10,10,10,10,10,10}},
    {0x2190, {0,4,8,31,8,4,0}},
    {0x2192, {0,4,2,31,2,4,0}},
    {0x21d2, {0,4,2,31,2,31,4}},
    {0x00b7, {0,0,0,4,0,0,0}},
    {0x2148, {2,0,6,4,4,8,12}},
    {0x212f, {0,0,14,17,30,16,14}},
    {0x02b3, {20,24,16,16,0,0,0}},
    {0x1d4d, {12,20,12,4,24,0,0}}
};

static void draw_character(int x, int y, uint32_t value, int bg, int fg) {
    size_t index;
    char text[2] = {'?', '\0'};
    /* NspireIO uses a fixed ASCII cell even for full-width text. */
    if (value >= 0xff01 && value <= 0xff5e) value -= 0xfee0;
    else if (value == 0x3000) value = ' ';
    if (value >= 0x20 && value <= 0x7e) {
        text[0] = (char)value;
    } else if (value == '\t' || value == '\r') {
        text[0] = ' ';
    } else {
        for (index = 0; index < sizeof(symbols) / sizeof(symbols[0]); ++index) {
            if (symbols[index].value == value) {
                unsigned row, column;
                for (row = 0; row < NIO_CHAR_HEIGHT; ++row)
                    for (column = 0; column < NIO_CHAR_WIDTH; ++column)
                        pixels[(y + row) * UI_WIDTH + x + column] =
                            row < 7 && (symbols[index].rows[row] & (16u >> column)) ? fg : bg;
                return;
            }
        }
    }
    nio_vram_pixel_puts(x, y, text, bg, fg);
}

void legacy_row(Ui *ui, Editor *editor, size_t line_offset, size_t line_number,
                size_t cursor_line, size_t cursor_column, int y) {
    pixels = ui_canvas_pixels(&editor_canvas);
    size_t line_end = editor_line_end(editor, line_offset);
    size_t column, offset = line_offset;
    uint32_t value;
    char number[24];

    snprintf(number, sizeof(number), "%5lu", (unsigned long)line_number);
    nio_vram_pixel_puts(2, y, number + strlen(number) - 5, PAPER, SELECTION);
    for (column = 0; column < ui->left_x && offset < line_end; ++column)
        offset += editor_character_at(editor, offset, &value);
    if (column < ui->left_x) return;
    for (column = 0; column < LEGACY_COLUMNS; ++column) {
        bool cursor = cursor_line == line_offset && cursor_column == ui->left_x + column;
        bool selected = editor_selected(editor, offset);
        int x = LEGACY_TEXT_X + (int)column * NIO_CHAR_WIDTH;
        int background = selected ? SELECTION : cursor ? CARET : PAPER;
        int foreground = selected || cursor ? PAPER : INK;
        bool end = offset == line_end;
        value = ' ';
        if (!end) offset += editor_character_at(editor, offset, &value);
        draw_character(x, y, value, background, foreground);
        if (cursor && selected) ui_fill(editor_canvas.gc, x, y, 1, NIO_CHAR_HEIGHT, 0xffffff);
        if (end) break;
    }
}
