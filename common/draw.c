#include "draw.h"
#include <string.h>

const UiTheme ui_themes[3] = {
    {0xffffff, 0x111111, 0x777777, 0x005bbb, 0xd8ebff, 0x000000},
    {0x111111, 0xe8e8e8, 0x999999, 0x80bfff, 0x26384a, 0xffffff},
    {0xf3ecd4, 0x24210f, 0x766f51, 0x4f7f3f, 0xdde7bf, 0x111111}
};

const uint16_t ui_folder_bitmap[UI_FOLDER_HEIGHT] = {
    0x700, 0x8f8, 0x80c, 0xbfe, 0xa03, 0xa03, 0xa03, 0x7fe
};

static const uint16_t folder_bitmap[16] = {
    0x0000, 0x0000, 0x3c00, 0x4200, 0x81f8, 0x800c, 0x9ffe, 0xa003,
    0xa003, 0xa003, 0xa003, 0xa003, 0xa003, 0x7fff, 0x3ffe, 0x0000
};

static void color(Gc gc, int rgb) {
    gui_gc_setColorRGB(gc, (rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255);
}

static uint32_t next_char(const char **text) {
    const unsigned char *p = (const unsigned char *)*text;
    unsigned char c = *p++;
    uint32_t value, minimum;
    unsigned need;
    if (c < 0x80) { *text = (const char *)p; return c; }
    if (c >= 0xc2 && c <= 0xdf) { value = c & 31; need = 1; minimum = 0x80; }
    else if (c >= 0xe0 && c <= 0xef) { value = c & 15; need = 2; minimum = 0x800; }
    else if (c >= 0xf0 && c <= 0xf4) { value = c & 7; need = 3; minimum = 0x10000; }
    else { *text = (const char *)p; return 0xfffd; }
    for (unsigned i = 0; i < need; ++i) {
        if ((*p & 0xc0) != 0x80) { *text = (const char *)p; return 0xfffd; }
        value = (value << 6) | (*p++ & 63);
    }
    *text = (const char *)p;
    return value < minimum || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff) ?
        0xfffd : value;
}

static int encode_u16(uint32_t value, uint16_t out[2]) {
    if (value <= 0xffff) { out[0] = (uint16_t)value; return 1; }
    value -= 0x10000;
    out[0] = 0xd800 | (value >> 10);
    out[1] = 0xdc00 | (value & 1023);
    return 2;
}

int ui_utf8_to_u16(const char *text, uint16_t *out, int capacity) {
    int n = 0;
    if (capacity <= 0) return 0;
    while (*text) {
        uint16_t units[2];
        int count = encode_u16(next_char(&text), units);
        if (n + count >= capacity) break;
        out[n++] = units[0];
        if (count == 2) out[n++] = units[1];
    }
    out[n] = 0;
    return n;
}

void ui_draw_text(Gc gc, const char *text, int x, int y, gui_gc_Font font, int rgb) {
    uint16_t line[UI_LINE_UNITS];
    ui_utf8_to_u16(text, line, UI_LINE_UNITS);
    ui_draw_u16(gc, line, x, y, font, rgb);
}

void ui_draw_text_clipped(Gc gc, const char *text, int x, int y, int width,
                          gui_gc_Font font, int rgb) {
    if (width <= 0) return;
    gui_gc_clipRect(gc, x, y, width, ui_line_height(gc, font), GC_CRO_SET);
    ui_draw_text(gc, text, x, y, font, rgb);
    gui_gc_clipRect(gc, 0, 0, UI_WIDTH, UI_HEIGHT, GC_CRO_SET);
}

void ui_draw_u16(Gc gc, const uint16_t *text, int x, int y, gui_gc_Font font, int rgb) {
    gui_gc_setFont(gc, font);
    color(gc, rgb);
    gui_gc_drawString(gc, (char *)text, x, y, GC_SM_TOP);
}

int ui_line_height(Gc gc, gui_gc_Font font) {
    static const uint16_t sample[] = {'M', 'g', 0x4e2d, 0};
    gui_gc_setFont(gc, font);
    /* String metrics include the extents used by drawString, including CJK. */
    return gui_gc_getStringSmallHeight(gc, font, (char *)sample, 0, 3) + 2;
}

static int paragraph(Gc gc, const char *text, int x, int y, int width, int height,
                     gui_gc_Font font, int rgb, unsigned first) {
    uint16_t line[UI_LINE_UNITS];
    int length = 0, pixels = 0, rows = 0;
    int advance_y = ui_line_height(gc, font);
    while (*text) {
        uint32_t value = next_char(&text);
        uint16_t units[3] = {0};
        int count = encode_u16(value, units);
        int advance = count == 2 ?
            gui_gc_getStringWidth(gc, font, (char *)units, 0, 2) :
            gui_gc_getCharWidth(gc, font, (short)value);
        if (advance <= 0) advance = ((int)font & 31) * count;
        if (value == '\n' || (length && (pixels + advance > width ||
                                        length + count >= UI_LINE_UNITS))) {
            line[length] = 0;
            if ((unsigned)rows >= first && y < height) {
                ui_draw_u16(gc, line, x, y, font, rgb);
                y += advance_y;
            }
            ++rows;
            length = pixels = 0;
            if (value == '\n') continue;
        }
        line[length++] = units[0];
        if (count == 2) line[length++] = units[1];
        pixels += advance;
    }
    if (length) {
        line[length] = 0;
        if ((unsigned)rows >= first && y < height) ui_draw_u16(gc, line, x, y, font, rgb);
        ++rows;
    }
    return rows;
}

int ui_draw_paragraph(Gc gc, const char *text, int x, int y, int width, int height,
                      gui_gc_Font font, int rgb, unsigned first_line) {
    if (width <= 0 || height <= 0) return 0;
    gui_gc_clipRect(gc, x, y, width, height, GC_CRO_SET);
    int rows = paragraph(gc, text, x, y, width, y + height, font, rgb, first_line);
    gui_gc_clipRect(gc, 0, 0, UI_WIDTH, UI_HEIGHT, GC_CRO_SET);
    return rows;
}

int ui_draw_wrapped(Gc gc, const char *text, int x, int y, int width, gui_gc_Font font, int rgb) {
    int rows = paragraph(gc, text, x, y, width, 0x7fffffff, font, rgb, 0);
    return y + rows * ui_line_height(gc, font);
}

void ui_fill(Gc gc, int x, int y, int width, int height, int rgb) {
    color(gc, rgb);
    gui_gc_fillRect(gc, x, y, width, height);
}

static void centered_u16(Gc gc, const uint16_t *text, int x, int y, int width,
                         int height, gui_gc_Font font, int rgb) {
    gui_gc_clipRect(gc, x, y, width, height, GC_CRO_SET);
    gui_gc_setFont(gc, font);
    color(gc, rgb);
    gui_gc_drawString(gc, (char *)text, x, y + height / 2, GC_SM_MIDDLE | GC_SM_NORMAL);
    gui_gc_clipRect(gc, 0, 0, UI_WIDTH, UI_HEIGHT, GC_CRO_SET);
}

void ui_draw_header(Gc gc, const UiTheme *theme, const char *title) {
    uint16_t line[UI_LINE_UNITS];
    ui_fill(gc, 0, 0, UI_WIDTH, UI_HEIGHT, theme->bg);
    ui_utf8_to_u16(title, line, UI_LINE_UNITS);
    centered_u16(gc, line, 8, 0, UI_WIDTH - 16, UI_LIST_Y - 2, Bold12, theme->fg);
}

void ui_draw_row_u16(Gc gc, const UiTheme *theme, int y, const uint16_t *text, bool selected) {
    if (selected) ui_fill(gc, 4, y - 2, UI_WIDTH - 8, UI_ROW_HEIGHT - 1, theme->highlight_bg);
    centered_u16(gc, text, 10, y - 2, UI_WIDTH - 20, UI_ROW_HEIGHT - 1, Regular10,
                 selected ? theme->highlight_fg : theme->fg);
}

void ui_draw_row(Gc gc, const UiTheme *theme, int y, const char *text, bool selected) {
    uint16_t line[UI_LINE_UNITS];
    ui_utf8_to_u16(text, line, UI_LINE_UNITS);
    ui_draw_row_u16(gc, theme, y, line, selected);
}

void ui_draw_row_text(Gc gc, const char *text, int x, int y, int width, gui_gc_Font font, int rgb) {
    if (width <= 0) return;
    uint16_t line[UI_LINE_UNITS];
    ui_utf8_to_u16(text, line, UI_LINE_UNITS);
    centered_u16(gc, line, x, y - 2, width, UI_ROW_HEIGHT - 1, font, rgb);
}

void ui_draw_table_row(Gc gc, const UiTheme *theme, int y, const char *text) {
    const int x = 10, width = UI_WIDTH - 20, split = 136;
    uint16_t line[UI_LINE_UNITS];
    ui_utf8_to_u16(text, line, UI_LINE_UNITS);
    uint16_t *value = line;
    while (*value && *value != '\t') ++value;
    if (*value) *value++ = 0;
    else value = NULL;
    centered_u16(gc, line, x + 4, y + 1, split - x - 8, UI_TABLE_ROW_HEIGHT - 1,
                 Regular9, theme->fg);
    if (!value) {
        /* The label may fill the UTF-16 buffer before the tab. */
        const char *tab = strchr(text, '\t');
        if (tab) {
            ui_utf8_to_u16(tab + 1, line, UI_LINE_UNITS);
            value = line;
        }
    }
    if (value)
        centered_u16(gc, value, split + 4, y + 1, x + width - split - 8,
                     UI_TABLE_ROW_HEIGHT - 1, Regular9, theme->fg);
}

void ui_draw_folder_icon(Gc gc, int x, int y, int rgb) {
    color(gc, rgb);
    for (int row = 0; row < 16; ++row) {
        int col = 0;
        while (col < 16) {
            if (!(folder_bitmap[row] & (1u << (15 - col)))) {
                ++col;
                continue;
            }
            int start = col++;
            while (col < 16 && (folder_bitmap[row] & (1u << (15 - col)))) ++col;
            gui_gc_fillRect(gc, x + start, y + row, col - start, 1);
        }
    }
}

void ui_draw_file_row(Gc gc, const UiTheme *theme, int y, const char *name,
                      bool directory, bool selected) {
    uint16_t text[UI_LINE_UNITS];
    int rgb = selected ? theme->highlight_fg : theme->fg;
    if (selected) ui_fill(gc, 4, y - 2, UI_WIDTH - 8, UI_ROW_HEIGHT - 1, theme->highlight_bg);
    if (directory) ui_draw_folder_icon(gc, 10, y + 1, rgb);
    ui_utf8_to_u16(name, text, UI_LINE_UNITS);
    centered_u16(gc, text, 40, y - 2, UI_WIDTH - 50, UI_ROW_HEIGHT - 1, Regular10, rgb);
}

void ui_draw_field_row(Gc gc, const UiTheme *theme, int y, const char *label,
                       const char *value, bool selected) {
    uint16_t text[UI_LINE_UNITS];
    int rgb = selected ? theme->highlight_fg : theme->fg;
    if (selected) ui_fill(gc, 4, y - 2, UI_WIDTH - 8, 2 * UI_ROW_HEIGHT - 1, theme->highlight_bg);
    ui_utf8_to_u16(label, text, UI_LINE_UNITS);
    centered_u16(gc, text, 10, y - 2, UI_WIDTH - 20, UI_ROW_HEIGHT - 1, Regular10, rgb);
    ui_utf8_to_u16(value, text, UI_LINE_UNITS);
    centered_u16(gc, text, 20, y + UI_ROW_HEIGHT - 2, UI_WIDTH - 30, UI_ROW_HEIGHT - 1, Regular10, rgb);
}

void ui_draw_checkbox(Gc gc, const UiTheme *theme, int y, const char *label, bool checked, bool selected) {
    uint16_t text[UI_LINE_UNITS];
    int rgb = selected ? theme->highlight_fg : theme->fg;
    int x = 10, top = y + 2;
    if (selected) ui_fill(gc, 4, y - 2, UI_WIDTH - 8, UI_ROW_HEIGHT - 1, theme->highlight_bg);
    ui_fill(gc, x, top, 13, 13, rgb);
    ui_fill(gc, x + 1, top + 1, 11, 11, theme->bg);
    if (checked) {
        for (int i = 0; i < 3; ++i) ui_fill(gc, x + 3 + i, top + 6 + i, 2, 2, rgb);
        for (int i = 1; i <= 5; ++i) ui_fill(gc, x + 5 + i, top + 8 - i, 2, 2, rgb);
    }
    ui_utf8_to_u16(label, text, UI_LINE_UNITS);
    centered_u16(gc, text, 30, y - 2, UI_WIDTH - 40, UI_ROW_HEIGHT - 1, Regular10, rgb);
}

void ui_draw_footer(Gc gc, const UiTheme *theme, const char *text) {
    uint16_t line[UI_LINE_UNITS];
    ui_utf8_to_u16(text, line, UI_LINE_UNITS);
    centered_u16(gc, line, 8, UI_FOOTER_Y, UI_WIDTH - 16, UI_HEIGHT - UI_FOOTER_Y, Regular9, theme->muted);
}

static int right_edge(Gc gc, const char *text, uint16_t *line) {
    int units = ui_utf8_to_u16(text, line, UI_LINE_UNITS);
    gui_gc_setFont(gc, Regular9);
    return UI_WIDTH - 8 - gui_gc_getStringWidth(gc, Regular9, (char *)line, 0, units);
}

void ui_draw_editor_header(Gc gc, const UiTheme *theme, const char *file,
                           bool modified, const char *mode) {
    uint16_t line[UI_LINE_UNITS];
    int x = right_edge(gc, mode, line);
    ui_fill(gc, 0, 0, UI_WIDTH, UI_HEIGHT, theme->bg);
    ui_draw_row_text(gc, file, 8, 4, x - (modified ? 32 : 16), Bold12, theme->fg);
    if (modified) ui_draw_row_text(gc, "*", x - 18, 4, 14, Bold12, theme->accent);
    centered_u16(gc, line, x, 2, UI_WIDTH - x, 20, Regular9, theme->accent);
    ui_fill(gc, 0, 24, UI_WIDTH, 1, theme->accent);
}

void ui_draw_editor_status(Gc gc, const UiTheme *theme, const char *position, const char *size) {
    uint16_t line[UI_LINE_UNITS];
    int x = right_edge(gc, size, line);
    ui_fill(gc, 0, UI_FOOTER_Y, UI_WIDTH, 1, theme->muted);
    ui_draw_row_text(gc, position, 8, UI_FOOTER_Y + 4, x - 16, Regular9, theme->fg);
    centered_u16(gc, line, x, UI_FOOTER_Y + 2, UI_WIDTH - x, 20, Regular9, theme->muted);
}
