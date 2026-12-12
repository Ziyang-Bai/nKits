#include "common/ui.h"
#include "canvas/keys.h"
#include "ThemeEditor/src/ui.h"
#include "common/resident.h"
#include "nUSB/src/ui.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    void *words[18];
    union { void *align; unsigned char bytes[64]; } context;
    void *surface[9];
    uint16_t *pixels;
    uint16_t image[320 * 240];
    int region[8], clip[4];
    uint16_t color;
} TestGc;

static TestGc parent;
static Gc global;
static TestGc *copied;
static uintptr_t ops[5];
static uint32_t finish_code[32];
static void *port;
static int screen_port, saved_slots[6];
static unsigned live;
static bool fail_copy, callback;
static int missing_native = -1;
unsigned canvas_irq;
bool is_cx2;
static uint16_t screen_image[320 * 240];
static int screen_type = SCR_TYPE_INVALID;
static bool information_recording;
static unsigned information_frames, information_lines;
static const char *const *information_titles, *const *information_first;
static unsigned information_expected, information_fallbacks;
static uint16_t information_text[18][UI_LINE_UNITS];

static TestGc *object(Gc gc) { return (TestGc *)gc; }

static void __attribute__((aligned(4))) set_port(void *value) { port = value; }

static void init_gc(TestGc *gc) {
    memset(gc, 0, sizeof(*gc));
    gc->words[0] = ops;
    gc->words[9] = gc->context.bytes;
    gc->pixels = gc->image;
    *(void ***)gc->context.bytes = gc->surface;
    gc->surface[8] = &gc->pixels;
    gc->clip[2] = 320;
    gc->clip[3] = 240;
}

static void corrupt_saved(Gc gc) {
    static const unsigned slots[] = {8, 10, 12, 13, 16, 17};
    for (unsigned i = 0; i < 6; ++i) gc[slots[i]] = &saved_slots[i];
    ((int *)gc[9])[5] = 91;
    ((int *)gc[9])[6] = 73;
}

static int begin_gc(Gc gc) {
    void *previous = port;
    corrupt_saved(gc);
    gc[10] = previous;
    port = gc[9];
    canvas_irq ^= 0xc0u;
    return 0;
}

static void finish_gc(Gc gc) {
    /* Native finish selects the GC again after restoring its old port. */
    port = gc[9];
    void *previous = gc[10];
    corrupt_saved(gc);
    gc[10] = previous;
    canvas_irq ^= 0xc0u;
}

static Gc copy_gc(Gc gc, int width, int height) {
    assert(port == gc[9]);
    assert(width == 320 && height == 240);
    canvas_irq ^= 0x80u;
    if (fail_copy) return NULL;
    TestGc *copy = malloc(sizeof(*copy));
    assert(copy);
    init_gc(copy);
    memcpy(copy->image, object(gc)->image, sizeof(copy->image));
    copied = copy;
    ++live;
    return copy->words;
}

static void region_gc(Gc gc, int x, int y, int w, int h, int sx, int sy, int sw, int sh) {
    int region[] = {x, y, w, h, sx, sy, sw, sh};
    memcpy(object(gc)->region, region, sizeof(region));
    canvas_irq ^= 0x80u;
}

static void free_gc(Gc gc) {
    assert(gc && gc != parent.words && live);
    if (object(gc) == copied) copied = NULL;
    free(gc);
    --live;
    canvas_irq ^= 0xc0u;
}

static void font_gc(Gc gc, gui_gc_Font font) { gc[8] = (void *)(uintptr_t)font; }
static void color_gc(Gc gc, int r, int g, int b) {
    object(gc)->color = (uint16_t)(((r & 248) << 8) | ((g & 252) << 3) | (b >> 3));
}
static void clip_gc(Gc gc, int x, int y, int w, int h, gui_gc_ClipRectOp op) {
    int clip[] = {x, y, w, h};
    assert(op == GC_CRO_SET);
    memcpy(object(gc)->clip, clip, sizeof(clip));
}
static void fill_gc(Gc gc, int x, int y, int w, int h) {
    TestGc *target = object(gc);
    assert(port == gc[9]);
    for (int row = y; row < y + h; ++row)
        for (int col = x; col < x + w; ++col)
            if (row >= 0 && row < 240 && col >= 0 && col < 320 &&
                row >= target->clip[1] && row < target->clip[1] + target->clip[3] &&
                col >= target->clip[0] && col < target->clip[0] + target->clip[2])
                target->image[row * 320 + col] = target->color;
}
static void draw_gc(Gc gc, char *text, int x, int y, gui_gc_StringMode mode) {
    const uint16_t *s = (const uint16_t *)text;
    (void)mode;
    if (information_recording) {
        assert(information_lines < sizeof(information_text) / sizeof(*information_text));
        unsigned length = 0;
        while (s[length]) {
            assert(length + 1 < UI_LINE_UNITS);
            information_text[information_lines][length] = s[length];
            ++length;
        }
        information_text[information_lines++][length] = 0;
    }
    while (*s++) { fill_gc(gc, x, y, 1, 1); x += 6; }
}

Gc gui_gc_global_GC(void) { assert(!callback); return global; }
int gui_gc_begin(Gc gc) { assert(!callback); return begin_gc(gc); }
void gui_gc_finish(Gc gc) { assert(!callback); finish_gc(gc); }
Gc gui_gc_copy(Gc gc, int w, int h) { assert(!callback); return copy_gc(gc, w, h); }
void gui_gc_setRegion(Gc gc, int x, int y, int w, int h, int sx, int sy, int sw, int sh) {
    assert(!callback); region_gc(gc, x, y, w, h, sx, sy, sw, sh);
}
void gui_gc_free(Gc gc) { assert(!callback); free_gc(gc); }
void gui_gc_setFont(Gc gc, gui_gc_Font font) { assert(!callback); font_gc(gc, font); }
void gui_gc_setColorRGB(Gc gc, int r, int g, int b) { assert(!callback); color_gc(gc, r, g, b); }
void gui_gc_clipRect(Gc gc, int x, int y, int w, int h, gui_gc_ClipRectOp op) {
    assert(!callback); clip_gc(gc, x, y, w, h, op);
}
void gui_gc_fillRect(Gc gc, int x, int y, int w, int h) { assert(!callback); fill_gc(gc, x, y, w, h); }
void gui_gc_drawString(Gc gc, char *text, int x, int y, gui_gc_StringMode mode) {
    assert(!callback); draw_gc(gc, text, x, y, mode);
}
int gui_gc_getFontHeight(Gc gc, gui_gc_Font font) { (void)gc; (void)font; return 10; }
int gui_gc_getStringSmallHeight(Gc gc, gui_gc_Font font, char *text, int start, int length) {
    (void)gc; (void)font; (void)text; (void)start; (void)length; return 10;
}
int gui_gc_getCharWidth(Gc gc, gui_gc_Font font, short value) {
    (void)gc; (void)font; (void)value; return 6;
}
int gui_gc_getStringWidth(Gc gc, gui_gc_Font font, char *text, int start, int length) {
    (void)gc; (void)font; (void)text; (void)start; return length * 6;
}
int lcd_type(void) { return SCR_320x240_565; }
bool lcd_init(int type) { screen_type = type; return true; }
unsigned resident_lock(void) { unsigned saved = canvas_irq; canvas_irq |= 0xc0u; return saved; }
void resident_unlock(unsigned mask) { canvas_irq = mask & 0xc0u; }
void *resident_native(unsigned entry) {
    if ((int)entry == missing_native) return NULL;
    switch (entry) {
        case e_gui_gc_copy: return copy_gc;
        case e_gui_gc_setRegion: return region_gc;
        case e_gui_gc_begin: return begin_gc;
        case e_gui_gc_finish: return finish_gc;
        case e_gui_gc_free: return free_gc;
        case e_gui_gc_setFont: return font_gc;
        case e_gui_gc_setColorRGB: return color_gc;
        case e_gui_gc_fillRect: return fill_gc;
        case e_gui_gc_drawString: return draw_gc;
        case e_gui_gc_clipRect: return clip_gc;
        default: abort();
    }
}

static void parent_unchanged(const UiGcState *saved, void *expected_port, unsigned mask) {
    UiGcState state = ui_gc_save(parent.words);
    assert(!memcmp(saved, &state, sizeof(state)));
    assert(port == expected_port);
    assert(canvas_irq == mask);
    for (unsigned i = 0; i < 320 * 240; ++i) assert(parent.image[i] == (uint16_t)(i * 17u + 3));
}

static void clone_contents(TestGc *gc) {
    static const int region[] = {0, 0, 320, 240, 0, 0, 320, 240};
    assert(gc && live);
    assert(!memcmp(gc->image, parent.image, sizeof(gc->image)));
    assert(!memcmp(gc->region, region, sizeof(region)));
    assert(gc->pixels != parent.pixels);
    gc->image[0] ^= 1;
    assert(gc->image[0] != parent.image[0]);
}

static void failures(void) {
    UiCanvas canvas;
    canvas_irq = 0x80u;
    assert(!ui_canvas_open(&canvas) && !canvas.gc);
    theme_ui_init();
    assert(!theme_ui_open(false));
    assert(!ui_gc_copy(NULL));
    assert(canvas_irq == 0x80u && !live);

    global = parent.words;
    theme_ui_init();
    UiGcState state = ui_gc_save(global);
    assert(!ui_canvas_open(&canvas) && !canvas.gc);
    assert(!theme_ui_open(false));
    parent_unchanged(&state, &screen_port, 0x80u);
    assert(!live);

    intptr_t offset = (intptr_t)(uintptr_t)set_port - (intptr_t)(uintptr_t)&finish_code[1] - 8;
    assert(!(offset & 3) && offset >= -0x2000000 && offset < 0x2000000);
    finish_code[0] = 0xe5900028u;
    finish_code[1] = 0xeb000000u | ((uint32_t)(offset / 4) & 0xffffffu);
    fail_copy = true;
    assert(!ui_canvas_open(&canvas) && !canvas.gc);
    parent_unchanged(&state, &screen_port, 0x80u);
    assert(!theme_ui_open(false));
    parent_unchanged(&state, &screen_port, 0x80u);
    callback = true;
    assert(!theme_ui_open(true));
    parent_unchanged(&state, &screen_port, 0x80u);
    fail_copy = false;
    missing_native = e_gui_gc_copy;
    assert(!theme_ui_open(true));
    parent_unchanged(&state, &screen_port, 0x80u);
    missing_native = -1;
    callback = false;
    assert(!live);
}

static void canvas_case(unsigned mask) {
    canvas_irq = mask;
    UiGcState state = ui_gc_save(global);
    Gc clone = ui_gc_copy(global);
    clone_contents(object(clone));
    canvas_irq = mask; /* The clone primitive leaves IRQ ownership to its caller. */
    parent_unchanged(&state, &screen_port, mask);
    gui_gc_free(clone);
    canvas_irq = mask;

    UiCanvas outer, inner;
    assert(ui_canvas_open(&outer));
    parent_unchanged(&state, &screen_port, mask);
    for (unsigned i = 0; i < 320 * 240; ++i) assert(ui_canvas_pixels(&outer)[i] == 0xffffu);
    for (unsigned i = 0; i < 3; ++i) {
        ui_canvas_begin(&outer);
        assert(outer.gc[10] == &screen_port && port == outer.gc[9]);
        ui_canvas_end(&outer);
        assert(port == &screen_port && canvas_irq == mask);
    }
    ui_canvas_begin(&outer);
    void *outer_port = port;
    unsigned nested_mask = canvas_irq;
    assert(ui_canvas_open(&inner));
    assert(port == outer_port && canvas_irq == nested_mask);
    ui_canvas_begin(&inner);
    assert(inner.gc[10] == outer_port && port == inner.gc[9]);
    ui_canvas_end(&inner);
    assert(port == outer_port && canvas_irq == nested_mask);
    ui_canvas_close(&inner);
    assert(port == outer_port && canvas_irq == nested_mask);
    ui_canvas_end(&outer);
    ui_canvas_close(&outer);
    assert(!outer.gc && !inner.gc && !live);
    parent_unchanged(&state, &screen_port, mask);
}

static void theme_case(bool native, unsigned mask) {
    canvas_irq = mask;
    UiGcState state = ui_gc_save(global);
    callback = native;
    assert(theme_ui_open(native));
    clone_contents(copied);
    parent_unchanged(&state, &screen_port, mask);
    theme_ui_clear("");
    theme_ui_box(5, 40, 3, 2, 0xf80000);
    uint16_t *pixels = theme_ui_pixels();
    assert(pixels == copied->image && pixels[40 * 320 + 5] == 0xf800u);
    assert(pixels[41 * 320 + 7] == 0xf800u);
    assert(pixels[40 * 320 + 4] != 0xf800u && pixels[40 * 320 + 8] != 0xf800u);
    parent_unchanged(&state, &screen_port, mask);
    theme_ui_close();
    assert(!live && !copied);
    parent_unchanged(&state, &screen_port, mask);
    callback = false;
}

static void information_equal(const uint16_t *actual, const char *expected) {
    uint16_t text[UI_LINE_UNITS];
    int length = ui_utf8_to_u16(expected, text, UI_LINE_UNITS);
    assert(!memcmp(actual, text, (size_t)(length + 1) * sizeof(*text)));
}

String string_new(void) { abort(); }
void string_set_utf16(String string, const char *text) { (void)string; (void)text; abort(); }
void string_free(String string) { (void)string; abort(); }
int _show_msgUserInput(int flags, String *fields, const char *title, const char *message) {
    (void)flags; (void)fields; (void)title; (void)message;
    abort();
}
int show_msgbox_2b(const char *title, const char *body, const char *first, const char *second) {
    (void)title; (void)body; (void)first; (void)second;
    abort();
}

void lcd_blit(void *pixels, int mode) {
    if (!information_recording) {
        assert(pixels != parent.pixels);
        assert(mode == SCR_320x240_565 && port == &screen_port);
        memcpy(screen_image, pixels, sizeof(screen_image));
        return;
    }
    assert(information_recording && information_frames < information_expected);
    assert(pixels && mode == SCR_320x240_565 && port == &screen_port);
    assert(canvas_irq & 0x80u);
    assert(information_lines >= 3);
    information_equal(information_text[0], information_titles[information_frames]);
    information_equal(information_text[1], information_first[information_frames]);
    ++information_frames;
    information_lines = 0;
}

void show_msgbox(const char *title, const char *body) {
    assert(!strcmp(title, "Example"));
    assert(!strcmp(body, "Cannot open information page."));
    assert(!canvas_irq);
    ++information_fallbacks;
}

static const char *const information_help[][3] = {
    {"Move", "移动", "Déplacer"},
    {"Open", "打开", "Ouvrir"},
    {"Save", "保存", "Enregistrer"},
    {"Cancel", "取消", "Annuler"},
    {"Select", "选择", "Choisir"},
    {"Find", "查找", "Rechercher"},
    {"Next", "下一项", "Suivant"},
    {"Previous", "上一项", "Précédent"},
    {"Back", "返回", "Retour"},
    {"Last help line", "最后一行帮助", "Dernière ligne d’aide"}
};

static void information_data(void) {
    const char *sections[] = {"Help", "帮助", "Aide"};
    const char *first[] = {"Move", "移动", "Déplacer"};
    const char *last[] = {"Last help line", "最后一行帮助", "Dernière ligne d’aide"};
    const char *warranty[] = {"No warranty; see LICENSE.", "不提供担保；详见 LICENSE。",
                              "Aucune garantie ; voir LICENSE."};
    UiInformationPage info;
    UiGcState state = ui_gc_save(global);
    unsigned mask = canvas_irq;
    callback = true;
    for (unsigned language = UI_ENGLISH; language <= UI_FRENCH; ++language) {
        ui_information_page(&info, language, "Example", "Description", information_help, 10, "GPL-3.0", 0);
        assert(info.pages == 4 && !info.page && info.count == 9);
        assert(!strcmp(info.section, sections[language]) && !strcmp(info.lines[0], first[language]));
        ui_information_page(&info, language, "Example", "Description", information_help, 10, "GPL-3.0", 1);
        assert(info.count == 1 && !strcmp(info.lines[0], last[language]));
        ui_information_page(&info, language, "Example", "Description", information_help, 10, "GPL-3.0", 2);
        assert(info.count == 9 && !strcmp(info.lines[0], "Example"));
        assert(!strcmp(info.lines[1], "Description"));
        ui_information_page(&info, language, "Example", "Description", information_help, 10, "GPL-3.0", 3);
        assert(info.count == 3 && !strcmp(info.lines[1], "GPL-3.0"));
        assert(!strcmp(info.lines[2], warranty[language]));
        ui_information_page(&info, language, "Example", "Description", information_help, 10, "GPL-3.0", 4);
        assert(!info.page && !strcmp(info.lines[0], first[language]));
        ui_information_page(&info, language, "Example", "Description", NULL, 0, "GPL-3.0", 0);
        assert(info.pages == 2 && !strcmp(info.lines[0], "Example"));
        assert(strcmp(info.section, sections[language]));
    }
    callback = false;
    parent_unchanged(&state, &screen_port, mask);
}

static void expect_frames(unsigned frames, const char *const *titles, const char *const *first) {
    information_expected = frames;
    information_frames = information_lines = 0;
    information_titles = titles;
    information_first = first;
    information_recording = true;
}

static void check_frames(void) {
    information_recording = false;
    assert(key_index == key_count && information_frames == information_expected);
    assert(!live && !copied);
}

static void information_run(const TestKey *keys, unsigned count, unsigned frames,
                            const char *const *titles, const char *const *first, bool about) {
    set_keys(keys, count);
    expect_frames(frames, titles, first);
    ui_information("Example", "Description", information_help, 10, "GPL-3.0", about);
    check_frames();
}

static void information_case(unsigned mask) {
    static const TestKey keys[] = {{8, 20}, {9, 20}, {8, 20}, {7, 20}, {2, 20}};
    static const TestKey held[] = {{8, 500}, {7, 20}, {2, 600}};
    static const char *const titles[] = {
        "Example - Help  1/4", "Example - Help  2/4", "Example - About  3/4",
        "Example - About  4/4", "Example - About  3/4"
    };
    static const char *const first[] = {"Move", "Last help line", "Example",
                                       "Copyright (c) 2026 Ziyang-Bai.", "Example"};
    static const TestKey wrap[] = {{7, 20}, {8, 20}, {1, 20}};
    static const char *const wrap_titles[] = {"Example - Help  1/4", "Example - About  4/4",
                                             "Example - Help  1/4"};
    static const char *const wrap_first[] = {"Move", "Copyright (c) 2026 Ziyang-Bai.", "Move"};
    static const TestKey menu[] = {{19, 20}};
    static const char *const about_title[] = {"Example - About  3/4"};
    static const char *const about_first[] = {"Example"};
    canvas_irq = mask;
    UiGcState state = ui_gc_save(global);
    ui_language_set(UI_ENGLISH);
    assert(ui_language() == UI_ENGLISH);
    information_run(keys, sizeof(keys) / sizeof(*keys), 5, titles, first, false);
    parent_unchanged(&state, &screen_port, mask);
    information_run(held, sizeof(held) / sizeof(*held), 5, titles, first, false);
    parent_unchanged(&state, &screen_port, mask);
    information_run(wrap, sizeof(wrap) / sizeof(*wrap), 3, wrap_titles, wrap_first, false);
    parent_unchanged(&state, &screen_port, mask);
    information_run(menu, 1, 1, about_title, about_first, true);
    parent_unchanged(&state, &screen_port, mask);
    fail_copy = true;
    unsigned fallbacks = information_fallbacks;
    ui_information("Example", "Description", NULL, 0, "GPL-3.0", true);
    assert(information_fallbacks == fallbacks + 1 && !live);
    fail_copy = false;
    parent_unchanged(&state, &screen_port, mask);
}

static void navigation_case(unsigned mask) {
    canvas_irq = mask;
    UiGcState state = ui_gc_save(global);
    UiCanvas canvas;
    const char *items[] = {"One", "Two", "Three", "Four", "Five"};
    const TestKey menu[] = {
        {KEY_NSPIRE_DOWN.id, 400}, {0, 20}, {KEY_NSPIRE_DOWN.id, 500}, {KEY_NSPIRE_ENTER.id, 600}
    };
    set_keys(menu, sizeof(menu) / sizeof(*menu));
    assert(ui_canvas_open(&canvas));
    assert(ui_menu(&canvas, "Menu", items, 5, 0) == 4);
    ui_canvas_close(&canvas);
    parent_unchanged(&state, &screen_port, mask);

    int number = 0, check = 0, choice = 0;
    const char *options[] = {"One", "Two", NULL};
    UiField fields[] = {
        {.type = UI_FIELD_NUMBER, .label = "Value", .value = &number, .max = 20, .step = 2},
        {.type = UI_FIELD_CHECK, .label = "Check", .value = &check},
        {.type = UI_FIELD_CHOICE, .label = "Choice", .value = &choice, .choices = options}
    };
    const TestKey form[] = {
        {KEY_NSPIRE_RIGHT.id, 500}, {KEY_NSPIRE_DOWN.id, 420}, {KEY_NSPIRE_LEFT.id, 420},
        {KEY_NSPIRE_ENTER.id, 600}, {KEY_NSPIRE_ENTER.id, 600}, {KEY_NSPIRE_UP.id, 20},
        {KEY_NSPIRE_RIGHT.id, 420}, {KEY_NSPIRE_TAB.id, 600}
    };
    set_keys(form, sizeof(form) / sizeof(*form));
    assert(ui_form("Form", fields, 3));
    assert(number == 6 && check == 1 && choice == 1);
    parent_unchanged(&state, &screen_port, mask);

    const char *body = "1\n2\n3\n4\n5\n6\n7\n8\n9\n10\n11\n12\n13\n14\n15\n16\n17\n18";
    const char *titles[] = {"Text", "Text", "Text", "Text", "Text"};
    const char *lines[] = {"1", "2", "3", "4", "4"};
    const TestKey scroll[] = {{KEY_NSPIRE_DOWN.id, 500}, {KEY_NSPIRE_ESC.id, 600}};
    set_keys(scroll, sizeof(scroll) / sizeof(*scroll));
    expect_frames(4, titles, lines);
    ui_message("Text", body);
    check_frames();
    parent_unchanged(&state, &screen_port, mask);

    const TestKey confirm[] = {
        {KEY_NSPIRE_DOWN.id, 500}, {KEY_NSPIRE_RIGHT.id, 420}, {KEY_NSPIRE_ENTER.id, 600}
    };
    set_keys(confirm, sizeof(confirm) / sizeof(*confirm));
    expect_frames(5, titles, lines);
    assert(ui_confirm("Text", body, "OK", "Cancel") == 1);
    assert(test_key_pressed(KEY_NSPIRE_ENTER));
    wait_no_key_pressed();
    check_frames();
    parent_unchanged(&state, &screen_port, mask);
}

static void information_table(unsigned mask) {
    char row[130];
    memset(row, 'A', 64);
    row[64] = '\t';
    memset(row + 65, 'B', 64);
    row[129] = 0;
    const char *const help[][3] = {{row, row, row}};
    canvas_irq = mask;
    UiGcState state = ui_gc_save(global);
    UiCanvas canvas;
    assert(ui_canvas_open(&canvas));
    ui_canvas_begin(&canvas);
    ui_information_draw(canvas.gc, UI_CHINESE, "Example", "Description", help, 1, "GPL-3.0", 0);
    const uint16_t *pixels = ui_canvas_pixels(&canvas);
    uint16_t bg = pixels[0];
    int y = UI_LIST_Y + UI_TABLE_ROW_HEIGHT / 2;
    assert(pixels[y * UI_WIDTH + 14] != bg && pixels[y * UI_WIDTH + 140] != bg);
    assert(pixels[y * UI_WIDTH + 134] == bg && pixels[y * UI_WIDTH + 314] == bg);
    for (int row_y = UI_LIST_Y; row_y <= UI_LIST_Y + UI_TABLE_ROW_HEIGHT; ++row_y) {
        assert(pixels[row_y * UI_WIDTH + 10] == bg);
        assert(pixels[row_y * UI_WIDTH + 136] == bg);
        assert(pixels[row_y * UI_WIDTH + 309] == bg);
    }
    ui_information_draw(canvas.gc, UI_CHINESE, "Example", "Description", help, 1, "GPL-3.0", 1);
    assert(pixels[y * UI_WIDTH + 136] == bg);
    ui_canvas_end(&canvas);
    ui_canvas_close(&canvas);
    parent_unchanged(&state, &screen_port, mask);
}

static void theme_table(bool native, unsigned mask) {
    char long_row[UI_LINE_UNITS + 32];
    memset(long_row, 'W', UI_LINE_UNITS);
    strcpy(long_row + UI_LINE_UNITS, "\t右列");
    const char *const rows[] = {
        "Esc\tBack", "选择配置文件\t切换配置", long_row,
        "Key\tA long action that must stay inside the right column"
    };
    uint16_t expected[UI_WIDTH * UI_HEIGHT];
    canvas_irq = mask;
    UiGcState state = ui_gc_save(global);
    UiCanvas canvas;
    assert(ui_canvas_open(&canvas));
    ui_canvas_begin(&canvas);
    ui_draw_header(canvas.gc, &ui_themes[0], "");
    for (unsigned i = 0; i < UI_VISIBLE_ROWS; ++i)
        ui_draw_table_row(canvas.gc, &ui_themes[0], UI_LIST_Y + (int)i * UI_TABLE_ROW_HEIGHT, rows[i % 4]);
    memcpy(expected, ui_canvas_pixels(&canvas), sizeof(expected));
    ui_canvas_end(&canvas);
    ui_canvas_close(&canvas);
    parent_unchanged(&state, &screen_port, mask);
    callback = native;
    assert(theme_ui_open(native));
    theme_ui_clear("");
    for (unsigned i = 0; i < UI_VISIBLE_ROWS; ++i)
        theme_ui_hint(UI_LIST_Y + (int)i * UI_TABLE_ROW_HEIGHT, rows[i % 4]);
    assert(!memcmp(expected, theme_ui_pixels(), sizeof(expected)));
    parent_unchanged(&state, &screen_port, mask);
    theme_ui_close();
    assert(!live && !copied);
    parent_unchanged(&state, &screen_port, mask);
    callback = false;
}

static void usb_case(unsigned mask) {
    Ui ui = {0};
    canvas_irq = mask;
    UiGcState state = ui_gc_save(global);
    assert(ui_init(&ui));
    parent_unchanged(&state, &screen_port, mask);
    ui_draw_error(&ui, "USB disconnected; restart nUSB");
    assert(memcmp(screen_image, parent.image, sizeof(screen_image)));
    parent_unchanged(&state, &screen_port, mask);
    ui_destroy(&ui);
    assert(!ui.initialized && !live && !copied);
    assert(screen_type == SCR_TYPE_INVALID);
    parent_unchanged(&state, &screen_port, mask);
    ui_destroy(&ui);
    parent_unchanged(&state, &screen_port, mask);

    fail_copy = true;
    assert(!ui_init(&ui));
    fail_copy = false;
    assert(!ui.initialized && !live && !copied);
    assert(screen_type == SCR_TYPE_INVALID);
    parent_unchanged(&state, &screen_port, mask);
}

int main(void) {
    init_gc(&parent);
    ops[4] = (uintptr_t)finish_code;
    parent.words[8] = &screen_port;
    parent.words[10] = &parent;
    parent.words[12] = parent.surface;
    parent.words[13] = parent.image;
    parent.words[16] = ops;
    parent.words[17] = finish_code;
    ((int *)parent.words[9])[5] = 13;
    ((int *)parent.words[9])[6] = -7;
    for (unsigned i = 0; i < 320 * 240; ++i) parent.image[i] = (uint16_t)(i * 17u + 3);
    port = &screen_port;
    failures();
    information_data();
    const unsigned masks[] = {0, 0x80u, 0xc0u};
    for (unsigned i = 0; i < sizeof(masks) / sizeof(*masks); ++i) {
        canvas_case(masks[i]);
        theme_case(false, masks[i]);
        theme_case(true, masks[i]);
        theme_table(false, masks[i]);
        theme_table(true, masks[i]);
        usb_case(masks[i]);
        information_case(masks[i]);
        navigation_case(masks[i]);
        information_table(masks[i]);
    }
    puts("canvas tests passed");
    return 0;
}
