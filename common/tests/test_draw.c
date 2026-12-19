#include "draw.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static struct {
    uint16_t text[UI_LINE_UNITS];
    int x, y, top, bottom, clip_x, clip_y, clip_w, clip_h, color;
} lines[64];
static unsigned line_count;
static gui_gc_Font selected_font;
static int clip_x, clip_y, clip_w = UI_WIDTH, clip_h = UI_HEIGHT;
static int pixels[UI_HEIGHT][UI_WIDTH];
static int selected_color;

void gui_gc_setFont(Gc gc, gui_gc_Font font) { (void)gc; selected_font = font; }
void gui_gc_setColorRGB(Gc gc, int r, int g, int b) {
    (void)gc;
    selected_color = (r << 16) | (g << 8) | b;
}
void gui_gc_fillRect(Gc gc, int x, int y, int w, int h) {
    (void)gc;
    assert(x >= 0 && y >= 0 && w >= 0 && h >= 0);
    assert(x + w <= UI_WIDTH && y + h <= UI_HEIGHT);
    for (int row = y; row < y + h; ++row)
        for (int col = x; col < x + w; ++col)
            if (col >= clip_x && col < clip_x + clip_w && row >= clip_y && row < clip_y + clip_h)
                pixels[row][col] = selected_color;
}
void gui_gc_clipRect(Gc gc, int x, int y, int w, int h, gui_gc_ClipRectOp op) {
    (void)gc; (void)op;
    clip_x = x; clip_y = y; clip_w = w; clip_h = h;
}
int gui_gc_getFontHeight(Gc gc, gui_gc_Font font) { (void)gc; (void)font; return 0; }
int gui_gc_getStringSmallHeight(Gc gc, gui_gc_Font font, char *text, int start, int length) {
    (void)gc; (void)font; (void)text; (void)start; (void)length;
    return selected_font ? 14 : 0;
}
int gui_gc_getCharWidth(Gc gc, gui_gc_Font font, short value) {
    (void)gc; (void)font;
    return value == 'i' ? 3 : value == 0x4e2d ? 12 : 7;
}
int gui_gc_getStringWidth(Gc gc, gui_gc_Font font, char *text, int start, int length) {
    const uint16_t *line = (const uint16_t *)text;
    int width = 0;
    for (int i = 0; i < length; ++i) width += gui_gc_getCharWidth(gc, font, line[start + i]);
    return width;
}
void gui_gc_drawString(Gc gc, char *text, int x, int y, gui_gc_StringMode mode) {
    const uint16_t *wide = (const uint16_t *)text;
    unsigned n = 0;
    int height = 14;
    (void)gc;
    for (const uint16_t *p = wide; *p; ++p)
        if (*p >= 0x2e80) height = 18;
    assert(line_count < sizeof(lines) / sizeof(lines[0]));
    while (wide[n]) { lines[line_count].text[n] = wide[n]; ++n; }
    lines[line_count].text[n] = 0;
    lines[line_count].x = x;
    lines[line_count++].y = y;
    int vertical = mode & 0x70;
    int top = vertical == GC_SM_MIDDLE ? y - height / 2 :
              vertical == GC_SM_BASELINE ? y - height : y + 4;
    lines[line_count - 1].top = top;
    lines[line_count - 1].bottom = top + height;
    lines[line_count - 1].clip_x = clip_x;
    lines[line_count - 1].clip_y = clip_y;
    lines[line_count - 1].clip_w = clip_w;
    lines[line_count - 1].clip_h = clip_h;
    lines[line_count - 1].color = selected_color;
}

static void conversion(void) {
    uint16_t text[8] = {0};
    assert(ui_utf8_to_u16("中éA", text, 8) == 3);
    assert(text[0] == 0x4e2d && text[1] == 0xe9 && text[2] == 'A' && text[3] == 0);
    text[3] = 0x1234;
    assert(ui_utf8_to_u16("中éA", text, 3) == 2);
    assert(text[0] == 0x4e2d && text[1] == 0xe9 && text[2] == 0 && text[3] == 0x1234);
    assert(ui_utf8_to_u16("\xe4\xb8", text, 8) == 1 && text[0] == 0xfffd);
    text[0] = 0x1234;
    assert(ui_utf8_to_u16("A", text, 0) == 0 && text[0] == 0x1234);
    assert(ui_utf8_to_u16("\xf0\x9f\x98\x80", text, 3) == 2);
    assert(text[0] == 0xd83d && text[1] == 0xde00 && !text[2]);
    assert(ui_utf8_to_u16("\xf0\x9f\x98\x80", text, 2) == 0 && !text[0]);
    assert(ui_utf8_to_u16("\xed\xa0\x80", text, 8) == 1 && text[0] == 0xfffd);
    static const char mixed[] = "A\xe8\xb5\x84\xf0\x9f\x98\x80" "B";
    static const uint16_t expected[] = {'A', 0x8d44, 0xd83d, 0xde00, 'B', 0};
    static const int lengths[] = {0, 0, 1, 2, 2, 4, 5, 5};
    assert(ui_utf8_to_u16(mixed, NULL, 0) == 0);
    for (int capacity = 0; capacity <= 7; ++capacity) {
        for (int i = 0; i < 8; ++i) text[i] = 0x1234;
        int used = ui_utf8_to_u16(mixed, text, capacity);
        assert(used == lengths[capacity]);
        assert(!memcmp(text, expected, (size_t)used * sizeof(*text)));
        if (capacity) assert(text[used] == 0);
        assert(text[capacity] == 0x1234);
    }
}

static void wrapping(void) {
    line_count = 0;
    int bottom = ui_draw_wrapped(NULL, "ii中A\nB", 8, 10, 18, Regular10, 0);
    assert(line_count == 3 && bottom == 58);
    assert(lines[0].text[0] == 'i' && lines[0].text[1] == 'i' &&
           lines[0].text[2] == 0x4e2d && lines[0].text[3] == 0);
    assert(lines[1].text[0] == 'A' && lines[1].text[1] == 0);
    assert(lines[2].text[0] == 'B' && lines[2].text[1] == 0);
    assert(lines[0].x == 8 && lines[0].y == 10 && lines[1].y == 26 && lines[2].y == 42);
    line_count = 0;
    assert(ui_draw_wrapped(NULL, "中", 0, 0, 4, Regular10, 0) == 16);
    assert(line_count == 1 && lines[0].text[0] == 0x4e2d && lines[0].text[1] == 0);
}

static void pages(void) {
    char text[402];
    for (unsigned i = 0; i < sizeof(text) - 2; ++i) text[i] = 'A';
    text[400] = 'Z'; text[401] = 0;
    line_count = 0;
    int rows = ui_draw_paragraph(NULL, text, 8, 30, 70, 32, Regular10, 0, 39);
    assert(rows == 41 && line_count == 2);
    assert(lines[1].text[0] == 'Z' && !lines[1].text[1]);
    assert(lines[0].y == 30 && lines[1].y == 46);
    assert(lines[0].clip_x == 8 && lines[0].clip_y == 30 &&
           lines[0].clip_w == 70 && lines[0].clip_h == 32);
    assert(clip_x == 0 && clip_y == 0 && clip_w == UI_WIDTH && clip_h == UI_HEIGHT);
    line_count = 0;
    ui_draw_row(NULL, &ui_themes[0], UI_LIST_Y, "A very long filename", true);
    assert(lines[0].clip_x == 10 && lines[0].clip_w == UI_WIDTH - 20);
    assert(lines[0].clip_y == UI_LIST_Y - 2 && lines[0].clip_h == UI_ROW_HEIGHT - 1);
}

static void rows(void) {
    static const char *labels[] = {"Hotkey: on", "快捷键：开", "Ctrl+. 截图"};
    int y = UI_LIST_Y;
    for (unsigned t = 0; t < sizeof(ui_themes) / sizeof(ui_themes[0]); ++t) {
        for (int selected = 0; selected < 2; ++selected) {
            for (unsigned i = 0; i < sizeof(labels) / sizeof(labels[0]); ++i) {
                line_count = 0;
                ui_draw_row(NULL, &ui_themes[t], y, labels[i], selected);
                int above = lines[0].top - (y - 2);
                int below = y + UI_ROW_HEIGHT - 3 - lines[0].bottom;
                assert(above >= 0 && below >= 0 && above == below);
                assert(lines[0].top >= lines[0].clip_y);
                assert(lines[0].bottom <= lines[0].clip_y + lines[0].clip_h);
            }
        }
    }
}

static void row_columns(void) {
    line_count = 0;
    ui_draw_row_text(NULL, "中文 1 KiB", 164, UI_LIST_Y, 146, Regular9, 0x123456);
    assert(lines[0].text[0] == 0x4e2d && lines[0].text[1] == 0x6587);
    assert(lines[0].x == 164 && lines[0].clip_x == 164 && lines[0].clip_w == 146);
    assert(lines[0].top >= UI_LIST_Y - 2 && lines[0].bottom <= UI_LIST_Y + UI_ROW_HEIGHT - 3);
    assert(lines[0].top - (UI_LIST_Y - 2) == UI_LIST_Y + UI_ROW_HEIGHT - 3 - lines[0].bottom);
    assert(clip_x == 0 && clip_y == 0 && clip_w == UI_WIDTH && clip_h == UI_HEIGHT);
}

static void table_rows(void) {
    char long_label[UI_LINE_UNITS + 32], long_value[UI_LINE_UNITS + 64] = "中文按键\t";
    memset(long_label, 'W', UI_LINE_UNITS);
    strcpy(long_label + UI_LINE_UNITS, "\t右列");
    size_t start = strlen(long_value);
    memset(long_value + start, 'W', UI_LINE_UNITS);
    long_value[start + UI_LINE_UNITS] = 0;
    const char *rows[] = {"Esc\tBack", "选择配置文件\t切换配置", long_label, long_value};
    for (unsigned i = 0; i < UI_VISIBLE_ROWS; ++i) {
        int y = UI_LIST_Y + (int)i * UI_TABLE_ROW_HEIGHT;
        line_count = 0;
        ui_draw_table_row(NULL, &ui_themes[0], y, rows[i % 4]);
        assert(line_count == 2);
        assert(lines[0].x == 14 && lines[0].clip_x == 14 && lines[0].clip_w == 118);
        assert(lines[1].x == 140 && lines[1].clip_x == 140 && lines[1].clip_w == 166);
        for (unsigned col = 0; col < 2; ++col) {
            assert(lines[col].clip_y == y + 1 && lines[col].clip_h == UI_TABLE_ROW_HEIGHT - 1);
            assert(lines[col].top >= y + 1 && lines[col].bottom <= y + UI_TABLE_ROW_HEIGHT);
        }
        if (i % 4 == 2)
            assert(lines[1].text[0] == 0x53f3 && lines[1].text[1] == 0x5217 && !lines[1].text[2]);
        assert(y + UI_TABLE_ROW_HEIGHT < UI_FOOTER_Y);
        assert(clip_x == 0 && clip_y == 0 && clip_w == UI_WIDTH && clip_h == UI_HEIGHT);
    }
}

static void editor_bars(void) {
    line_count = 0;
    ui_draw_header(NULL, &ui_themes[0], "TaskManager - 设置");
    assert(lines[0].top >= 0 && lines[0].bottom <= UI_LIST_Y - 2);
    line_count = 0;
    ui_draw_editor_header(NULL, &ui_themes[0], "中文.txt", true, "Ctrl Shift CAPS ASCII");
    assert(line_count == 3 && lines[0].text[0] == 0x4e2d && lines[0].text[1] == 0x6587);
    assert(lines[0].clip_x + lines[0].clip_w <= lines[1].x && lines[1].text[0] == '*');
    assert(lines[1].clip_x + lines[1].clip_w <= lines[2].x);
    assert(lines[2].clip_w >= 7 * (int)strlen("Ctrl Shift CAPS ASCII"));
    for (unsigned i = 0; i < line_count; ++i)
        assert(lines[i].top >= 0 && lines[i].bottom <= 24);
    line_count = 0;
    ui_draw_editor_status(NULL, &ui_themes[0], "行1 列1", "UTF-16LE   12345678 B");
    assert(line_count == 2 && lines[0].clip_x + lines[0].clip_w <= lines[1].x);
    for (unsigned i = 0; i < line_count; ++i)
        assert(lines[i].top >= UI_FOOTER_Y && lines[i].bottom <= UI_HEIGHT);
}

static void checkboxes(void) {
    const char *label = "A long checkbox label that can use the whole row";
    uint16_t text[UI_LINE_UNITS];
    int y = UI_LIST_Y + (UI_VISIBLE_ROWS - 1) * UI_ROW_HEIGHT;
    ui_utf8_to_u16(label, text, UI_LINE_UNITS);
    for (unsigned t = 0; t < sizeof(ui_themes) / sizeof(ui_themes[0]); ++t) {
        const UiTheme *theme = &ui_themes[t];
        for (int selected = 0; selected < 2; ++selected) {
            int rgb = selected ? theme->highlight_fg : theme->fg;
            for (int row = 0; row < UI_HEIGHT; ++row)
                for (int col = 0; col < UI_WIDTH; ++col) pixels[row][col] = -1;
            for (int checked = 0; checked < 2; ++checked) {
                int marks = 0;
                line_count = 0;
                ui_draw_checkbox(NULL, theme, y, label, checked, selected);
                assert(line_count == 1);
                assert(!memcmp(lines[0].text, text, (strlen(label) + 1) * sizeof(text[0])));
                assert(lines[0].x == 30 && lines[0].color == rgb);
                assert(lines[0].top - (y - 2) == y + UI_ROW_HEIGHT - 3 - lines[0].bottom);
                assert(lines[0].clip_x == 30 && lines[0].clip_w == UI_WIDTH - 40);
                assert(lines[0].clip_y == y - 2 && lines[0].clip_h == UI_ROW_HEIGHT - 1);
                assert(clip_x == 0 && clip_y == 0 && clip_w == UI_WIDTH && clip_h == UI_HEIGHT);
                for (int row = 0; row < UI_HEIGHT; ++row) {
                    for (int col = 0; col < UI_WIDTH; ++col) {
                        int expected = -1;
                        if (selected && col >= 4 && col < UI_WIDTH - 4 &&
                            row >= y - 2 && row < y + UI_ROW_HEIGHT - 3)
                            expected = theme->highlight_bg;
                        if (col >= 10 && col < 23 && row >= y + 2 && row < y + 15)
                            expected = rgb;
                        if (col > 10 && col < 22 && row > y + 2 && row < y + 14) {
                            expected = theme->bg;
                            if (checked && pixels[row][col] == rgb) {
                                ++marks;
                                continue;
                            }
                        }
                        assert(pixels[row][col] == expected);
                    }
                }
                assert(checked ? marks >= 16 && marks <= 40 : marks == 0);
                if (checked) {
                    assert(pixels[y + 8][13] == rgb && pixels[y + 10][15] == rgb);
                    assert(pixels[y + 5][20] == rgb);
                    assert(pixels[y + 5][13] == theme->bg && pixels[y + 10][20] == theme->bg);
                }
            }
            line_count = 0;
            ui_draw_checkbox(NULL, theme, y, label, false, selected);
            for (int row = y + 3; row < y + 14; ++row)
                for (int col = 11; col < 22; ++col) assert(pixels[row][col] == theme->bg);
        }
    }
}

static void file_rows(void) {
    static const char name[] = "A\xe4\xb8\xad.txt";
    static const uint16_t expected[] = {'A', 0x4e2d, '.', 't', 'x', 't', 0};
    int y = UI_LIST_Y + (UI_VISIBLE_ROWS - 1) * UI_ROW_HEIGHT;
    for (unsigned t = 0; t < sizeof(ui_themes) / sizeof(ui_themes[0]); ++t) {
        const UiTheme *theme = &ui_themes[t];
        for (int selected = 0; selected < 2; ++selected) {
            int bg = selected ? theme->highlight_bg : theme->bg;
            int fg = selected ? theme->highlight_fg : theme->fg;
            for (int directory = 0; directory < 2; ++directory) {
                for (int row = 0; row < UI_HEIGHT; ++row)
                    for (int col = 0; col < UI_WIDTH; ++col) pixels[row][col] = theme->bg;
                line_count = 0;
                ui_draw_file_row(NULL, theme, y, name, directory, selected);
                assert(line_count == 1);
                assert(!memcmp(lines[0].text, expected, sizeof(expected)));
                assert(lines[0].x == 40 && lines[0].color == fg);
                assert(lines[0].clip_x == 40 && lines[0].clip_w == UI_WIDTH - 50);
                assert(lines[0].top - (y - 2) == y + UI_ROW_HEIGHT - 3 - lines[0].bottom);
                assert(clip_x == 0 && clip_y == 0 && clip_w == UI_WIDTH && clip_h == UI_HEIGHT);
                assert(pixels[y + 3][12] == (directory ? fg : bg));
                assert(pixels[y + 15][12] == (directory ? fg : bg));
                assert(pixels[y + 1][30] == bg && pixels[y + 11][20] == bg);
                for (int row = 0; row < UI_HEIGHT; ++row)
                    if (row < y - 2 || row >= y + UI_ROW_HEIGHT - 3)
                        for (int col = 0; col < UI_WIDTH; ++col)
                            assert(pixels[row][col] == theme->bg);
            }
        }
    }
}

static void fields(void) {
    static const uint16_t label[] = {
        '/', 'd', 'o', 'c', 'u', 'm', 'e', 'n', 't', 's', ' ',
        0x4e0b, 0x7684, 0x5df2, 0x6709, 0x6587, 0x4ef6, 0x5939, 0xff1a, 0
    };
    int y = UI_LIST_Y + (UI_VISIBLE_ROWS - 2) * UI_ROW_HEIGHT;
    for (int selected = 0; selected < 2; ++selected) {
        line_count = 0;
        ui_draw_field_row(NULL, &ui_themes[0], y, "/documents 下的已有文件夹：", "/", selected);
        assert(line_count == 2 && !memcmp(lines[0].text, label, sizeof(label)));
        assert(lines[0].clip_x == 10 && lines[0].clip_w == UI_WIDTH - 20);
        assert(lines[1].text[0] == '/' && lines[1].text[1] == 0);
        assert(lines[1].x > lines[0].x && lines[1].clip_w >= UI_WIDTH - 30);
        assert(lines[0].bottom <= lines[1].top);
        assert(lines[1].bottom <= UI_FOOTER_Y);
    }
    line_count = 0;
    ui_draw_footer(NULL, &ui_themes[0], "方向键选/改 Enter编辑 Tab保存 Esc返回");
    assert(lines[0].top >= UI_FOOTER_Y && lines[0].bottom <= UI_HEIGHT);
    assert(lines[0].top - UI_FOOTER_Y == UI_HEIGHT - lines[0].bottom);
}

int main(void) {
    conversion();
    wrapping();
    pages();
    rows();
    row_columns();
    table_rows();
    editor_bars();
    checkboxes();
    file_rows();
    fields();
    puts("shared UI drawing tests passed");
    return 0;
}
