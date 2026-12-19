#include "ui.h"
#include "ime_ui.h"
#include "common/editor_keys.h"
#include "common/ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
    return false; \
} } while (0)

typedef struct { uint16_t value; int x, y, width, height, baseline; } Glyph;
static Glyph glyphs[512];
static unsigned glyph_count;
static int clip_x, clip_y, clip_width = UI_WIDTH, rgb, caret_x;
static int background[UI_WIDTH], caret_color;
static char status[64];
static int candidate_x[5], candidate_y, candidate_width;
static gui_gc_Font current_font;

static int advance(gui_gc_Font font, uint16_t value) {
    int extra = font == Regular11 ? 1 : 0;
    if (value == 'i') return 2 + extra;
    if (value == 'W') return 9 + extra;
    if (value == ' ') return 3 + extra;
    if (value >= 0x4e00) return 14;
    if (value >= 128) return 8;
    return 5 + extra;
}

static int glyph_height(gui_gc_Font font, uint16_t value) {
    return value >= 0x4e00 ? 18 : font == Regular11 ? 16 : 13;
}

void gui_gc_setFont(Gc gc, gui_gc_Font font) { (void)gc; current_font = font; }
void gui_gc_setColorRGB(Gc gc, int r, int g, int b) {
    (void)gc; rgb = r << 16 | g << 8 | b;
}
void gui_gc_drawString(Gc gc, char *text, int x, int y, gui_gc_StringMode mode) {
    const uint16_t *p = (const uint16_t *)text;
    (void)gc;
    if (y >= UI_FOOTER_Y && current_font == Regular9 && p[0] >= '1' && p[0] <= '5') {
        candidate_x[p[0] - '1'] = x;
        candidate_y = y;
    }
    if (y >= UI_FOOTER_Y && p[0] == 0x4e2d) candidate_width = clip_width;
    if (y < UI_EDITOR_Y && current_font == Regular9) {
        size_t i = 0;
        while (p[i] && i + 1 < sizeof(status)) {
            status[i] = (char)p[i];
            ++i;
        }
        status[i] = 0;
    }
    if (y < UI_EDITOR_Y || y >= UI_FOOTER_Y || clip_x == 0) return;
    while (*p && glyph_count < sizeof(glyphs) / sizeof(glyphs[0])) {
        int width = advance(current_font, *p), height = glyph_height(current_font, *p);
        int baseline = (mode & GC_SM_BASELINE) ? y : y + height;
        glyphs[glyph_count++] = (Glyph){*p, x, clip_y, width, height, baseline};
        x += width;
        ++p;
    }
}
void gui_gc_fillRect(Gc gc, int x, int y, int width, int height) {
    (void)gc; (void)height;
    if (y == UI_EDITOR_Y)
        for (int i = x; i < x + width && i < clip_x + clip_width; ++i)
            if (i >= clip_x) background[i] = rgb;
    if (y >= UI_EDITOR_Y && y < UI_FOOTER_Y && width == 1 && clip_x) {
        caret_x = x;
        caret_color = rgb;
    }
}
void gui_gc_clipRect(Gc gc, int x, int y, int width, int height, gui_gc_ClipRectOp op) {
    (void)gc; (void)height; (void)op;
    clip_x = x; clip_y = y; clip_width = width;
}
int gui_gc_getStringWidth(Gc gc, gui_gc_Font font, char *text, int start, int length) {
    const uint16_t *p = (const uint16_t *)text;
    int width = 0;
    (void)gc;
    for (int i = 0; i < length; ++i) width += advance(font, p[start + i]);
    return width;
}
int gui_gc_getStringSmallHeight(Gc gc, gui_gc_Font font, char *text, int start, int length) {
    const uint16_t *p = (const uint16_t *)text;
    int height = 0;
    (void)gc;
    for (int i = 0; i < length; ++i) {
        int h = glyph_height(font, p[start + i]);
        if (h > height) height = h;
    }
    return height;
}
bool ui_canvas_open(UiCanvas *canvas) { canvas->gc = (Gc)1; return true; }
void ui_canvas_close(UiCanvas *canvas) { (void)canvas; }
void ui_canvas_begin(UiCanvas *canvas) { (void)canvas; }
void ui_canvas_end(UiCanvas *canvas) { (void)canvas; }
uint16_t *ui_canvas_pixels(const UiCanvas *canvas) { (void)canvas; return NULL; }
void lcd_blit(void *buffer, int mode) { (void)buffer; (void)mode; }
UiLanguage ui_language_init(void) { return UI_ENGLISH; }
const char *ui_text(const char *english, const char *chinese, const char *french) {
    (void)chinese; (void)french;
    return english;
}

static void draw(Ui *ui, Editor *editor) {
    glyph_count = 0;
    caret_x = -1;
    status[0] = 0;
    ui_draw(ui, editor, NULL, false, ui->modifiers);
}

static bool test_layout(const char *path) {
    static const uint16_t mixed[] = {'W', 'i', ' ', 'i', 'W', 0x4e2d, 0x03b1};
    TextBuffer buffer;
    Editor editor;
    Ui ui;
    int start, x;
    FILE *file = fopen(path, "wb");
    CHECK(file != NULL);
    CHECK(fputs("Wi iW\xe4\xb8\xad\xce\xb1\r\n", file) >= 0);
    CHECK(fclose(file) == 0);
    CHECK(text_buffer_open(&buffer, path));
    editor_init(&editor, &buffer);
    CHECK(ui_init(&ui));
    draw(&ui, &editor);
    CHECK(glyph_count == sizeof(mixed) / sizeof(mixed[0]));
    start = x = glyphs[0].x;
    CHECK(caret_x == start);
    CHECK(glyphs[5].height <= glyphs[0].height + 2);
    for (unsigned i = 0; i < glyph_count; ++i) {
        CHECK(glyphs[i].value == mixed[i] && glyphs[i].x == x);
        CHECK(glyphs[i].baseline == glyphs[0].baseline);
        x += glyphs[i].width;
    }
    for (unsigned i = 0; i < sizeof(mixed) / sizeof(mixed[0]); ++i) {
        CHECK(editor_move(&editor, EDIT_MOVE_RIGHT));
        draw(&ui, &editor);
        start += glyphs[i].width;
        CHECK(caret_x == start);
    }
    CHECK(editor_move(&editor, EDIT_MOVE_END));
    draw(&ui, &editor);
    CHECK(caret_x == start);
    CHECK(editor_select(&editor, EDIT_MOVE_RIGHT));
    draw(&ui, &editor);
    CHECK(caret_x == glyphs[0].x);
    CHECK(background[start] != background[start - 1]);
    CHECK(background[start + advance(Regular11, ' ')] == background[start - 1]);

    editor_init(&editor, &buffer);
    for (unsigned i = 0; i < 6; ++i) CHECK(editor_move(&editor, EDIT_MOVE_RIGHT));
    CHECK(editor_select(&editor, EDIT_MOVE_LEFT));
    ui.modifiers = EDITOR_SHIFT;
    draw(&ui, &editor);
    CHECK(strstr(status, "Shift") && !strstr(status, "Ctrl"));
    CHECK(glyph_count == sizeof(mixed) / sizeof(mixed[0]));
    CHECK(glyphs[5].value == 0x4e2d && caret_x == glyphs[5].x);
    CHECK(background[caret_x] != background[caret_x - 1]);
    CHECK(background[caret_x] == background[glyphs[6].x - 1]);
    CHECK(background[glyphs[6].x] == background[caret_x - 1]);
    CHECK(caret_color != background[caret_x]);
    ui_draw(&ui, &editor, NULL, true, EDITOR_CTRL | EDITOR_SHIFT);
    CHECK(strstr(status, "Ctrl") && strstr(status, "Shift") && strstr(status, "CAPS"));
    ui.modifiers = 0;
    draw(&ui, &editor);
    CHECK(!strstr(status, "Ctrl") && !strstr(status, "Shift") && !strstr(status, "CAPS"));
    unsigned rows = editor.visible_rows;
    ImeView view = {.preedit = "zhong", .count = 5, .total = 6, .selected = 2,
                    .candidates = {"钟", "种", "中华人民共和国", "重", "众"}};
    ui.composition = &view;
    draw(&ui, &editor);
    CHECK(editor.visible_rows + 1 == rows && candidate_y < UI_HEIGHT);
    CHECK(candidate_x[0] > 0 && candidate_x[4] < UI_WIDTH);
    for (int i = 1; i < 5; ++i) CHECK(candidate_x[i] > candidate_x[i - 1]);
    CHECK(candidate_width >= 7 * advance(Regular10, 0x4e2d));
    view.preedit = "";
    view.count = view.total = 0;
    draw(&ui, &editor);
    CHECK(editor.visible_rows == rows && caret_x == glyphs[5].x);
    ui_destroy(&ui);
    text_buffer_close(&buffer);

    file = fopen(path, "wb");
    CHECK(file && fputs("aＡ１ｉb", file) >= 0 && !fclose(file));
    CHECK(text_buffer_open(&buffer, path));
    editor_init(&editor, &buffer);
    CHECK(ui_init(&ui));
    CHECK(editor_move(&editor, EDIT_MOVE_END));
    draw(&ui, &editor);
    CHECK(glyph_count == 5 && glyphs[1].value == 'A' && glyphs[2].value == '1' && glyphs[3].value == 'i');
    CHECK(glyphs[4].x == glyphs[0].x + glyphs[0].width + 3 * advance(Regular11, 0xff21));
    CHECK(caret_x == glyphs[4].x + glyphs[4].width);
    ui_destroy(&ui);
    text_buffer_close(&buffer);

    file = fopen(path, "wb");
    CHECK(file != NULL);
    for (int i = 0; i < 80; ++i) CHECK(fputc('i', file) != EOF);
    CHECK(fputc('\n', file) != EOF);
    for (int i = 0; i < 80; ++i) CHECK(fputc('W', file) != EOF);
    CHECK(fclose(file) == 0);
    CHECK(text_buffer_open(&buffer, path));
    editor_init(&editor, &buffer);
    CHECK(ui_init(&ui));
    CHECK(editor_move(&editor, EDIT_MOVE_END));
    draw(&ui, &editor);
    x = glyphs[0].x;
    CHECK(caret_x == x + 80 * glyphs[0].width);
    unsigned first_row = 0;
    for (unsigned i = 0; i < glyph_count; ++i)
        if (glyphs[i].y == UI_EDITOR_Y) ++first_row;
    CHECK(first_row == 80);
    CHECK(editor_move(&editor, EDIT_MOVE_DOWN));
    draw(&ui, &editor);
    CHECK(glyph_count > 0 && glyphs[0].value == 'W');
    CHECK(caret_x >= x && caret_x < UI_WIDTH);
    CHECK(glyphs[0].x <= x && glyphs[0].x + glyphs[0].width > x);
    CHECK(caret_x == glyphs[glyph_count - 1].x + glyphs[glyph_count - 1].width);
    CHECK(editor_move(&editor, EDIT_MOVE_UP));
    draw(&ui, &editor);
    CHECK(glyph_count >= 80 && glyphs[0].value == 'i' && glyphs[0].x == x);
    CHECK(caret_x == x + 80 * glyphs[0].width);
    CHECK(editor_move(&editor, EDIT_MOVE_DOWN));
    draw(&ui, &editor);
    CHECK(editor_move(&editor, EDIT_MOVE_HOME));
    draw(&ui, &editor);
    CHECK(caret_x == x && glyphs[0].x == x);
    CHECK(clip_width == UI_WIDTH);
    ui_destroy(&ui);
    text_buffer_close(&buffer);
    return true;
}

int main(void) {
    char path[] = "/tmp/nedit-layout-XXXXXX";
    int fd = mkstemp(path);
    if (fd < 0) return 1;
    close(fd);
    bool ok = test_layout(path);
    remove(path);
    if (!ok) return 1;
    puts("PASS nEdit UI: native glyph advances, Unicode selection, modifiers, pixel scrolling");
    return 0;
}
