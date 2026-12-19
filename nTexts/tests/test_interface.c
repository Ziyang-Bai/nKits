#include "interface.h"
#include "app_strings.h"
#include "app.h"
#include "library.h"
#include "reader.h"
#include "settings.h"
#include "../common/ui.h"
#include "../common/browser.h"

#include <assert.h>
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "%s:%d: check failed: %s\n", __func__, __LINE__, #condition); \
        return 0; \
    } \
} while (0)

typedef struct {
    uint16_t text[UI_LINE_UNITS];
    int x, y, color, clip_x, clip_y, clip_w, clip_h;
    gui_gc_Font font;
} DrawnText;

typedef struct {
    DrawnText text[32];
    unsigned count;
    int background;
} Frame;

static Frame frames[96], drawing;
static unsigned frame_count;
static gui_gc_Font selected_font;
static int selected_color, clip_x, clip_y, clip_w, clip_h;
static int char_width = 1;
static int keys[96];
static unsigned key_count, key_pos, hold_ms[96];
static int key_held, releasing, allow_exhaustion;
static jmp_buf exhausted;
static void (*fatal_handler)(int);
static int input_accepted;
static uint16_t input_value[16];
static int gc_token;
static Gc gc = &gc_token;
static const char *documents = ".";
static UiLanguage selected_language = UI_ENGLISH;
static UiLanguage os_language = UI_ENGLISH;

UiLanguage ui_language_init(void) { return selected_language = os_language; }
void ui_language_set(UiLanguage language) { selected_language = language; }
void ui_information(const char *program, const char *description,
                    const char *const help[][3], unsigned count,
                    const char *license, bool about) {
    (void)program; (void)description; (void)help; (void)count; (void)license; (void)about;
}

/* Keep the actual interface and draw.c paths; only the device boundary is fake. */
void gui_gc_begin(Gc canvas) {
    (void)canvas;
    memset(&drawing, 0, sizeof(drawing));
    clip_x = clip_y = 0;
    clip_w = UI_WIDTH;
    clip_h = UI_HEIGHT;
}
void ui_gc_finish(Gc canvas) { (void)canvas; }
void gui_gc_blit_to_screen(Gc canvas) {
    (void)canvas;
    assert(frame_count < sizeof(frames) / sizeof(frames[0]));
    frames[frame_count++] = drawing;
}
void gui_gc_setFont(Gc canvas, gui_gc_Font font) { (void)canvas; selected_font = font; }
void gui_gc_setColorRGB(Gc canvas, int red, int green, int blue) {
    (void)canvas;
    selected_color = (red << 16) | (green << 8) | blue;
}
void gui_gc_drawLine(Gc canvas, int x, int y, int x2, int y2) {
    (void)canvas; (void)x; (void)y; (void)x2; (void)y2;
}
void gui_gc_fillRect(Gc canvas, int x, int y, int width, int height) {
    (void)canvas;
    if (x == 0 && y == 0 && width == UI_WIDTH && height == UI_HEIGHT)
        drawing.background = selected_color;
}
void gui_gc_clipRect(Gc canvas, int x, int y, int width, int height, gui_gc_ClipRectOp op) {
    (void)canvas; (void)op;
    clip_x = x; clip_y = y; clip_w = width; clip_h = height;
}
int gui_gc_getFontHeight(Gc canvas, gui_gc_Font font) { (void)canvas; return (int)font; }
int gui_gc_getStringSmallHeight(Gc canvas, gui_gc_Font font, char *text, int start, int length) {
    (void)canvas; (void)text; (void)start; (void)length;
    return font == Regular9 ? 22 : 18;
}
int gui_gc_getCharWidth(Gc canvas, gui_gc_Font font, short value) {
    (void)canvas; (void)font; (void)value;
    return char_width;
}
int gui_gc_getStringWidth(Gc canvas, gui_gc_Font font, char *text, int start, int length) {
    (void)canvas; (void)font; (void)text; (void)start;
    return length * char_width;
}
void gui_gc_drawString(Gc canvas, char *text, int x, int y, gui_gc_StringMode mode) {
    const uint16_t *wide = (const uint16_t *)text;
    DrawnText *out;
    unsigned i = 0;
    (void)canvas; (void)mode;
    assert(drawing.count < sizeof(drawing.text) / sizeof(drawing.text[0]));
    out = &drawing.text[drawing.count++];
    while (wide[i]) {
        assert(i + 1 < UI_LINE_UNITS);
        out->text[i] = wide[i];
        ++i;
    }
    out->text[i] = 0;
    out->font = selected_font;
    out->color = selected_color;
    out->x = x; out->y = y;
    out->clip_x = clip_x; out->clip_y = clip_y;
    out->clip_w = clip_w; out->clip_h = clip_h;
}

int isKeyPressed(int key) {
    if (releasing) return 0;
    if (key_pos == key_count) {
        if (allow_exhaustion) longjmp(exhausted, 1);
        fprintf(stderr, "interface did not return after %u keys\n", key_count);
        abort();
    }
    if (keys[key_pos] != key) return 0;
    key_held = 1;
    return 1;
}
int any_key_pressed(void) { return key_held; }
void msleep(unsigned milliseconds) {
    if (releasing) {
        releasing = 0;
    } else if (key_held) {
        if (hold_ms[key_pos] > milliseconds) hold_ms[key_pos] -= milliseconds;
        else {
            ++key_pos;
            key_held = 0;
            releasing = 1;
        }
    }
}
unsigned nl_ndless_rev(void) { return 123; }
unsigned nl_hwsubtype(void) { return 7; }
const char *get_documents_dir(void) { return documents; }
void app_log(const char *tag, const char *fmt, ...) { (void)tag; (void)fmt; }
void (*interface_test_signal(int sig, void (*handler)(int)))(int) {
    if (sig == SIGFPE) fatal_handler = handler;
    return SIG_DFL;
}
bool ui_input_u16(const char *title, const char *label, const uint16_t *initial,
                  uint16_t *output, size_t capacity) {
    size_t i = 0;
    (void)title; (void)label; (void)initial;
    while (i + 1 < capacity && input_value[i]) { output[i] = input_value[i]; ++i; }
    if (capacity) output[i] = 0;
    return input_accepted;
}

void enable_relative_paths(char **argv) { (void)argv; }
scr_type_t lcd_type(void) { return SCR_320x240_565; }
int lcd_init(scr_type_t type) { (void)type; return 1; }
Gc gui_gc_global_GC(void) { return gc; }
void gui_gc_setRegion(Gc canvas, int x, int y, int w, int h, int a, int b, int c, int d) {
    (void)canvas; (void)x; (void)y; (void)w; (void)h;
    (void)a; (void)b; (void)c; (void)d;
}
int show_1numeric_input(const char *title, const char *message, const char *label,
                        int *value, int minimum, int maximum) {
    (void)title; (void)message; (void)label; (void)value; (void)minimum; (void)maximum;
    return 0;
}

static void start(const int *events, unsigned count) {
    assert(count <= sizeof(keys) / sizeof(keys[0]));
    memcpy(keys, events, count * sizeof(keys[0]));
    key_count = count;
    key_pos = frame_count = 0;
    memset(hold_ms, 0, sizeof(hold_ms));
    key_held = releasing = allow_exhaustion = 0;
    char_width = 1;
    app_locale = 1;
}

static int text_is(const DrawnText *drawn, const char *text) {
    uint16_t wide[UI_LINE_UNITS];
    int n = ui_utf8_to_u16(text, wide, UI_LINE_UNITS);
    return !memcmp(drawn->text, wide, (size_t)(n + 1) * sizeof(wide[0]));
}

static int same_body(unsigned a, unsigned b) {
    if (frames[a].count != frames[b].count) return 0;
    return !memcmp(&frames[a].text[1], &frames[b].text[1],
                   (frames[a].count - 2) * sizeof(frames[a].text[0]));
}

static int themed(unsigned frame, unsigned theme, gui_gc_Font font) {
    Frame *f = &frames[frame];
    CHECK(f->count >= 2);
    CHECK(f->background == ui_themes[theme].bg);
    CHECK(f->text[0].font == Bold12 && f->text[0].color == ui_themes[theme].fg);
    for (unsigned i = 1; i + 1 < f->count; ++i) {
        DrawnText *line = &f->text[i];
        CHECK(line->font == font && line->color == ui_themes[theme].fg);
        CHECK(line->x == 10 && line->y == UI_LIST_Y + (int)(i - 1) * (font == Regular9 ? 24 : 20));
        CHECK(line->clip_x == 10 && line->clip_y == UI_LIST_Y);
        CHECK(line->clip_w == 300 && line->clip_h == 180);
    }
    CHECK(f->text[f->count - 1].font == Regular9);
    CHECK(f->text[f->count - 1].color == ui_themes[theme].muted);
    return 1;
}

static int messages(void) {
    static const int events[] = {KEY_NSPIRE_UP, KEY_NSPIRE_LEFT, KEY_NSPIRE_RIGHT,
        KEY_NSPIRE_DOWN, KEY_NSPIRE_DOWN, KEY_NSPIRE_DOWN, KEY_NSPIRE_LEFT,
        KEY_NSPIRE_UP, KEY_NSPIRE_RET};
    static const int tops[] = {0, 0, 0, 1, 2, 3, 3, 2, 1};
    static const int close[] = {KEY_NSPIRE_DOWN, KEY_NSPIRE_RIGHT, KEY_NSPIRE_ESC};
    AppState app;
    char text[128] = "";
    storage_app_defaults(&app);
    for (unsigned i = 0; i < 12; ++i) sprintf(text + strlen(text), "R%02u\n", i);
    for (unsigned theme = 0; theme < 3; ++theme) {
        app.theme = (int)theme;
        start(events, sizeof(events) / sizeof(events[0]));
        app_message(gc, &app, "Message", text);
        CHECK(frame_count == 9 && key_pos == key_count);
        for (unsigned i = 0; i < frame_count; ++i) {
            char first[8];
            sprintf(first, "R%02d", tops[i]);
            CHECK(themed(i, theme, Regular10));
            CHECK(text_is(&frames[i].text[0], "Message"));
            CHECK(text_is(&frames[i].text[1], first));
            CHECK(frames[i].count == 11);
            CHECK(text_is(&frames[i].text[10], "Up/Down scroll Enter/Esc back"));
        }
        start(close, sizeof(close) / sizeof(close[0]));
        app_message(gc, &app, "Fits", "0\n1\n2\n3\n4\n5\n6\n7\n8");
        CHECK(frame_count == 3 && same_body(0, 1) && same_body(1, 2));
        CHECK(text_is(&frames[0].text[10], "Esc/Enter back"));
        start(close, sizeof(close) / sizeof(close[0]));
        app_message(gc, &app, "Empty", "");
        CHECK(frame_count == 3 && frames[0].count == 2);
        CHECK(text_is(&frames[0].text[1], "Esc/Enter back"));
    }
    return 1;
}

static int errors(void) {
    static const int events[] = {KEY_NSPIRE_RIGHT, KEY_NSPIRE_DOWN, KEY_NSPIRE_LEFT,
        KEY_NSPIRE_UP, KEY_NSPIRE_ENTER};
    AppState app;
    storage_app_defaults(&app);
    app.theme = 2;
    debug_set_runtime(gc, &app, SCR_320x240_565);
    start(events, sizeof(events) / sizeof(events[0]));
    debug_fail("reader", "%s", "a\nb\nc\nd\ne\nf\ng\nh\ni\nj\nk\nl");
    CHECK(frame_count == 5 && same_body(0, 1) && same_body(2, 3) && same_body(0, 4));
    CHECK(text_is(&frames[0].text[1], "An error occurred"));
    CHECK(text_is(&frames[2].text[1], "Where:"));
    CHECK(themed(0, 2, Regular10));
    CHECK(text_is(&frames[0].text[frames[0].count - 1], "Up/Down scroll Enter/Esc back"));
    app.theme = 99;
    start(events + 4, 1);
    debug_fail(NULL, "short");
    CHECK(app.theme == 0 && themed(0, 0, Regular10));
    return 1;
}


static int hints(const char *directory) {
    static const int events[] = {KEY_NSPIRE_LEFT, KEY_NSPIRE_RIGHT, KEY_NSPIRE_DOWN,
        KEY_NSPIRE_DOWN, KEY_NSPIRE_RIGHT, KEY_NSPIRE_DOWN, KEY_NSPIRE_UP,
        KEY_NSPIRE_LEFT, KEY_NSPIRE_ESC};
    static const char *first[] = {"Up/Down", "Up/Down", "Enter", "Enter", "Enter",
                                  "Enter", "Enter", "Up/Down", "Up/Down"};
    static const int close[] = {KEY_NSPIRE_RET};
    static const int disable[] = {KEY_NSPIRE_0};
    static const int fail[] = {KEY_NSPIRE_0, KEY_NSPIRE_RET};
    AppState app, saved;
    char blocked[600], bad_directory[640];
    FILE *fp;
    storage_app_defaults(&app);
    debug_set_runtime(gc, &app, SCR_320x240_565);
    app.theme = 2;
    shortcut_hints_reset();
    start(events, sizeof(events) / sizeof(events[0]));
    CHECK(shortcut_hints(gc, &app, directory, SHORTCUT_HOME, 0, 0) == 1);
    CHECK(frame_count == 9 && key_pos == key_count);
    for (unsigned i = 0; i < frame_count; ++i) {
        CHECK(frames[i].background == ui_themes[2].bg && frames[i].count == 20);
        CHECK(frames[i].text[0].font == Bold12 && frames[i].text[0].color == ui_themes[2].fg);
        for (unsigned j = 1; j + 1 < frames[i].count; ++j) {
            DrawnText *cell = &frames[i].text[j];
            int x = j % 2 ? 14 : 140, width = j % 2 ? 118 : 166;
            int y = UI_LIST_Y + (int)((j - 1) / 2) * UI_TABLE_ROW_HEIGHT;
            CHECK(cell->font == Regular9 && cell->color == ui_themes[2].fg);
            CHECK(cell->x == x && cell->y == y + UI_TABLE_ROW_HEIGHT / 2);
            CHECK(cell->clip_x == x && cell->clip_w == width);
            CHECK(cell->clip_y == y + 1 && cell->clip_h == UI_TABLE_ROW_HEIGHT - 1);
        }
        CHECK(frames[i].text[19].font == Regular9 && frames[i].text[19].color == ui_themes[2].muted);
        CHECK(text_is(&frames[i].text[1], first[i]));
    }
    CHECK(text_is(&frames[0].text[2], "Select book or action"));
    CHECK(same_body(0, 1) && same_body(5, 6));
    start(close, 1);
    CHECK(shortcut_hints(gc, &app, directory, SHORTCUT_HOME, 0, 0) == 0 && frame_count == 0);
    CHECK(shortcut_hints(gc, &app, directory, SHORTCUT_HOME, 0, 1) == 1 && frame_count == 1);
    shortcut_hints_reset();
    start(close, 1);
    CHECK(shortcut_hints(gc, &app, directory, SHORTCUT_BROWSER, 0, 0) == 1);
    CHECK(text_is(&frames[0].text[0], "Library shortcuts"));
    start(close, 1);
    CHECK(shortcut_hints(gc, &app, directory, SHORTCUT_READER, 1, 0) == 1);
    CHECK(text_is(&frames[0].text[0], "Search shortcuts"));
    start(close, 1);
    CHECK(shortcut_hints(gc, &app, directory, SHORTCUT_READER, 0, 0) == 0 && frame_count == 0);
    CHECK(shortcut_hints(gc, &app, directory, SHORTCUT_READER, 0, 1) == 1);
    CHECK(text_is(&frames[0].text[0], "Reader shortcuts"));
    start(disable, 1);
    CHECK(shortcut_hints(gc, &app, directory, SHORTCUT_HOME, 0, 1) == 1);
    CHECK(app.shortcut_hints_disabled == 1);
    CHECK(storage_load_app(&saved, directory) && saved.shortcut_hints_disabled == 1);
    shortcut_hints_reset();
    start(close, 1);
    CHECK(shortcut_hints(gc, &app, directory, SHORTCUT_HOME, 0, 0) == 0 && frame_count == 0);
    CHECK(shortcut_hints(gc, &app, directory, SHORTCUT_HOME, 0, 1) == 1);
    app.shortcut_hints_disabled = 0;
    CHECK(storage_save_app(&app, directory));
    snprintf(blocked, sizeof(blocked), "%s/hints-not-directory", directory);
    fp = fopen(blocked, "wb");
    CHECK(fp && fclose(fp) == 0);
    snprintf(bad_directory, sizeof(bad_directory), "%s/child", blocked);
    documents = bad_directory;
    start(fail, 2);
    CHECK(shortcut_hints(gc, &app, bad_directory, SHORTCUT_HOME, 0, 1) == 1);
    CHECK(frame_count == 2 && key_pos == 2 && app.shortcut_hints_disabled == 0);
    CHECK(text_is(&frames[1].text[1], "An error occurred"));
    documents = directory;
    CHECK(storage_load_app(&saved, directory) && saved.shortcut_hints_disabled == 0);
    CHECK(remove(blocked) == 0);
    return 1;
}

static int inputs(void) {
    uint16_t out[8];
    input_accepted = 1;
    input_value[0] = 0;
    CHECK(!request_u16_input("Input", "Text", NULL, out, 8) && !out[0]);
    input_value[0] = 'A'; input_value[1] = 0;
    CHECK(request_u16_input("Input", "Text", NULL, out, 8) && out[0] == 'A');
    input_accepted = 0;
    CHECK(!request_u16_input("Input", "Text", NULL, out, 8));
    return 1;
}

static int highlighted(unsigned frame, const char *label) {
    for (unsigned i = 0; i < frames[frame].count; ++i)
        if (text_is(&frames[frame].text[i], label) &&
            frames[frame].text[i].color == ui_themes[0].highlight_fg) return 1;
    return 0;
}

static int list_position(void) {
    const char *items[] = {"00", "01", "02", "03", "04", "05",
                           "06", "07", "08", "09", "10", "11"};
    static const int enter[] = {KEY_NSPIRE_ENTER};
    static const int back[] = {KEY_NSPIRE_ESC};
    static const int scroll[] = {KEY_NSPIRE_DOWN, KEY_NSPIRE_DOWN, KEY_NSPIRE_ENTER};
    AppState app;
    int sel = 10, top = 3;
    storage_app_defaults(&app);
    start(enter, 1);
    CHECK(choose_list_rows(gc, &app, "Menu", items, NULL, 0, 12, -1, &sel, &top) == 10);
    CHECK(sel == 10 && top == 3 && text_is(&frames[0].text[1], "03"));
    CHECK(highlighted(0, "10"));
    start(back, 1);
    CHECK(choose_list_rows(gc, &app, "Menu", items, NULL, 0, 12, -1, &sel, &top) == -1);
    CHECK(sel == 10 && top == 3 && text_is(&frames[0].text[1], "03"));
    CHECK(highlighted(0, "10"));
    start(scroll, 3);
    hold_ms[0] = 450;
    hold_ms[1] = 100;
    CHECK(choose_list_rows(gc, &app, "Menu", items, NULL, 0, 12, -1, &sel, &top) == 1);
    CHECK(sel == 1 && top == 0 && highlighted(3, "01"));
    return 1;
}

static int settings_position(const char *directory) {
    static const uint16_t pattern[] = {'X', '*', 0};
    static const int events[] = {KEY_NSPIRE_DOWN, KEY_NSPIRE_DOWN, KEY_NSPIRE_DOWN,
        KEY_NSPIRE_ENTER, KEY_NSPIRE_DOWN, KEY_NSPIRE_ENTER, KEY_NSPIRE_ESC,
        KEY_NSPIRE_ESC, KEY_NSPIRE_ESC};
    static const int input_cancel[] = {KEY_NSPIRE_4, KEY_NSPIRE_ENTER,
        KEY_NSPIRE_ESC, KEY_NSPIRE_ESC};
    static const int toggle[] = {KEY_NSPIRE_DOWN, KEY_NSPIRE_RIGHT, KEY_NSPIRE_ESC};
    AppState app;
    storage_app_defaults(&app);
    CHECK(chapter_rules_add(&app.chapter_rules, pattern) == 1);
    start(events, sizeof(events) / sizeof(events[0]));
    CHECK(settings_menu(gc, &app, directory, NULL) == 0);
    CHECK(key_pos == key_count && frame_count == 9 && app.chapter_rules.count == 1);
    CHECK(highlighted(7, "X*") && highlighted(8, "4. Chapter rules: 1"));
    storage_app_defaults(&app);
    input_accepted = 0;
    start(input_cancel, sizeof(input_cancel) / sizeof(input_cancel[0]));
    CHECK(settings_menu(gc, &app, directory, NULL) == 0);
    CHECK(key_pos == key_count && frame_count == 4 && app.chapter_rules.count == 0);
    CHECK(highlighted(2, "Add rule") && highlighted(3, "4. Chapter rules: 0"));
    int margin = app.margin_choice;
    start(toggle, 3);
    hold_ms[0] = hold_ms[1] = 450;
    CHECK(settings_menu(gc, &app, directory, NULL) == 0);
    CHECK(app.margin_choice == !margin && frame_count == 4);
    return 1;
}

static int directories(const char *directory) {
    static const int events[] = {
        KEY_NSPIRE_DOWN, KEY_NSPIRE_DOWN, KEY_NSPIRE_DOWN, KEY_NSPIRE_DOWN,
        KEY_NSPIRE_DOWN, KEY_NSPIRE_DOWN, KEY_NSPIRE_DOWN, KEY_NSPIRE_DOWN,
        KEY_NSPIRE_DOWN, KEY_NSPIRE_DOWN, KEY_NSPIRE_ENTER, KEY_NSPIRE_ENTER,
        KEY_NSPIRE_ESC, KEY_NSPIRE_ESC, KEY_NSPIRE_ESC
    };
    AppState app;
    char root[600], path[640], out[512];
    snprintf(root, sizeof(root), "%s/browser-docs", directory);
    CHECK(mkdir(root, 0777) == 0);
    for (unsigned i = 0; i < 12; ++i) {
        snprintf(path, sizeof(path), "%s/D%02u", root, i);
        CHECK(mkdir(path, 0777) == 0);
    }
    snprintf(path, sizeof(path), "%s/D10/sub", root);
    CHECK(mkdir(path, 0777) == 0);
    documents = root;
    storage_app_defaults(&app);
    app.shortcut_hints_disabled = 1;
    start(events, sizeof(events) / sizeof(events[0]));
    CHECK(!browse_files(gc, &app, directory, out, sizeof(out)));
    CHECK(key_pos == key_count && frame_count == 15);
    CHECK(highlighted(13, "sub"));
    CHECK(highlighted(14, "D10") && text_is(&frames[14].text[1], "D03"));
    documents = directory;
    return 1;
}

static int reading(const char *directory) {
    static const int events[] = {KEY_NSPIRE_RIGHT, KEY_NSPIRE_DOWN, KEY_NSPIRE_ESC};
    char path[512], data_dir[512];
    AppState app;
    FILE *file;
    CHECK(storage_init(data_dir, sizeof(data_dir)));
    CHECK(browser_join_path(path, sizeof(path), directory, "pages.txt"));
    file = fopen(path, "wb");
    CHECK(file);
    for (int i = 0; i < 60; ++i) CHECK(fprintf(file, "%02d\n", i) > 0);
    CHECK(fclose(file) == 0);
    storage_app_defaults(&app);
    app.shortcut_hints_disabled = 1;
    app.font_choice = 0;
    debug_set_runtime(gc, &app, SCR_320x240_565);
    start(events, 3);
    hold_ms[0] = hold_ms[1] = 450;
    CHECK(open_reader(path, gc, &app, data_dir));
    CHECK(key_pos == key_count && frame_count >= 5);
    CHECK(text_is(&frames[frame_count - 3].text[0], "20"));
    CHECK(text_is(&frames[frame_count - 1].text[0], "22"));
    start(events + 2, 1);
    CHECK(open_reader(path, gc, &app, data_dir));
    CHECK(text_is(&frames[0].text[0], "22"));

    static const int search[] = {KEY_NSPIRE_F, KEY_NSPIRE_ESC, KEY_NSPIRE_B,
                                 KEY_NSPIRE_ESC, KEY_NSPIRE_ESC};
    TextFile text;
    BookState book;
    app.theme = 2;
    input_accepted = 1;
    ui_utf8_to_u16("22", input_value, 16);
    start(search, sizeof(search) / sizeof(search[0]));
    CHECK(open_reader(path, gc, &app, data_dir) && key_pos == key_count);
    CHECK(text_is(&frames[1].text[3], "22") && frames[1].text[3].color == ui_themes[2].highlight_fg);
    CHECK(text_is(&frames[2].text[3], "23") && frames[2].text[3].color == ui_themes[2].fg);
    CHECK(text_open(&text, path) && storage_load_book(&book, &text, data_dir));
    text_close(&text);
    CHECK(book.bookmark_count == 1 && book.bookmarks[0].position.source_line == 21);
    CHECK(book.bookmarks[0].position.byte_offset == book.progress.byte_offset);
    return 1;
}

static int wrapped_lines(const char *directory) {
    static const int events[] = {KEY_NSPIRE_RIGHT, KEY_NSPIRE_DOWN, KEY_NSPIRE_UP,
        KEY_NSPIRE_DOWN, KEY_NSPIRE_DOWN, KEY_NSPIRE_ESC};
    char path[512], data_dir[512];
    AppState app;
    FILE *file;
    CHECK(storage_init(data_dir, sizeof(data_dir)));
    CHECK(browser_join_path(path, sizeof(path), directory, "wrapped.txt"));
    file = fopen(path, "wb");
    CHECK(file && fputs("first\r\nstart", file) >= 0);
    for (int i = 0; i < 900; ++i) CHECK(fputc('x', file) != EOF);
    CHECK(fputs("\r\n中文\r\nlast", file) >= 0 && fclose(file) == 0);
    storage_app_defaults(&app);
    app.shortcut_hints_disabled = 1;
    app.font_choice = 0;
    debug_set_runtime(gc, &app, SCR_320x240_565);
    start(events, sizeof(events) / sizeof(events[0]));
    char_width = 8;
    CHECK(open_reader(path, gc, &app, data_dir));
    CHECK(key_pos == key_count && frame_count >= 6);
    CHECK(frames[frame_count - 5].text[0].text[0] == 'x');
    CHECK(text_is(&frames[frame_count - 4].text[0], "中文"));
    CHECK(frames[frame_count - 3].text[0].text[0] == 's');
    CHECK(text_is(&frames[frame_count - 2].text[0], "中文"));
    CHECK(text_is(&frames[frame_count - 1].text[0], "last"));
    return 1;
}

static int home_position(const char *directory) {
    static const int browse[] = {KEY_NSPIRE_DOWN, KEY_NSPIRE_DOWN, KEY_NSPIRE_ENTER,
        KEY_NSPIRE_DOWN, KEY_NSPIRE_DOWN, KEY_NSPIRE_DOWN, KEY_NSPIRE_DOWN,
        KEY_NSPIRE_ENTER, KEY_NSPIRE_ESC, KEY_NSPIRE_ESC};
    static const int settings[] = {KEY_NSPIRE_DOWN, KEY_NSPIRE_DOWN, KEY_NSPIRE_DOWN, KEY_NSPIRE_0,
        KEY_NSPIRE_DOWN, KEY_NSPIRE_DOWN, KEY_NSPIRE_DOWN, KEY_NSPIRE_DOWN,
        KEY_NSPIRE_ENTER, KEY_NSPIRE_ESC, KEY_NSPIRE_ESC};
    static const int recent[] = {KEY_NSPIRE_DOWN, KEY_NSPIRE_0,
        KEY_NSPIRE_DOWN, KEY_NSPIRE_DOWN, KEY_NSPIRE_DOWN, KEY_NSPIRE_DOWN,
        KEY_NSPIRE_ENTER, KEY_NSPIRE_ESC, KEY_NSPIRE_ESC};
    const int *events[] = {browse, settings, recent};
    const unsigned counts[] = {sizeof(browse) / sizeof(browse[0]),
        sizeof(settings) / sizeof(settings[0]), sizeof(recent) / sizeof(recent[0])};
    const char *labels[] = {"0 Browse files", "(-) Settings", "3. b.txt  0%"};
    AppState app;
    char root[600], path[640], data_dir[600];
    char *argv[] = {"nTexts.tns", NULL};
    FILE *fp;
    snprintf(root, sizeof(root), "%s/home-docs", directory);
    CHECK(mkdir(root, 0777) == 0);
    documents = root;
    CHECK(storage_init(data_dir, sizeof(data_dir)));
    for (char name = 'a'; name <= 'c'; ++name) {
        snprintf(path, sizeof(path), "%s/%c.txt", root, name);
        fp = fopen(path, "wb");
        CHECK(fp && fprintf(fp, "book %c\nnext", name) > 0 && fclose(fp) == 0);
    }
    for (unsigned i = 0; i < 3; ++i) {
        storage_app_defaults(&app);
        app.locale = 1;
        app.shortcut_hints_disabled = 1;
        app.recent_count = 2;
        CHECK(browser_join_path(app.recents[0].path, sizeof(app.recents[0].path), root, "a.txt"));
        CHECK(browser_join_path(app.recents[1].path, sizeof(app.recents[1].path), root, "b.txt"));
        CHECK(storage_save_app(&app, data_dir));
        start(events[i], counts[i]);
        CHECK(ntexts_app_main(1, argv) == 0 && key_pos == key_count);
        CHECK(text_is(&frames[frame_count - 2].text[0], "book c"));
        CHECK(highlighted(frame_count - 1, labels[i]));
    }
    {
        char *direct_argv[] = {"nTexts.tns", path, NULL};
        static const int direct[] = {KEY_NSPIRE_DOWN, KEY_NSPIRE_ESC};
        static const int resume[] = {KEY_NSPIRE_ENTER, KEY_NSPIRE_ESC, KEY_NSPIRE_ESC};
        snprintf(path, sizeof(path), "%s/c.txt", root);
        start(direct, 2);
        CHECK(ntexts_app_main(2, direct_argv) == 0 && key_pos == key_count);
        CHECK(text_is(&frames[frame_count - 1].text[0], "next"));
        start(resume, 3);
        CHECK(ntexts_app_main(1, argv) == 0 && key_pos == key_count);
        CHECK(text_is(&frames[frame_count - 2].text[0], "next"));
        CHECK(text_is(&frames[frame_count - 1].text[0], "nTexts"));
    }
    documents = directory;
    return 1;
}

static int home_actions(const char *directory) {
    static const int exit[] = {KEY_NSPIRE_UP, KEY_NSPIRE_ENTER};
    static const int help[] = {KEY_NSPIRE_DOWN, KEY_NSPIRE_DOWN, KEY_NSPIRE_ENTER, KEY_NSPIRE_ESC};
    static const int about[] = {KEY_NSPIRE_DOWN, KEY_NSPIRE_DOWN, KEY_NSPIRE_DOWN,
        KEY_NSPIRE_ENTER, KEY_NSPIRE_ESC};
    static const int esc[] = {KEY_NSPIRE_ESC};
    const int *events[] = {exit, help, about, esc};
    const unsigned counts[] = {2, 4, 5, 1};
    const char *labels[][4] = {
        {"退出", "帮助", "关于", "0浏览文档"},
        {"Exit", "Help", "About", "0 Browse files"},
        {"Quitter", "Aide", "À propos", "0 Parcourir les fichiers"}
    };
    const UiLanguage languages[] = {UI_CHINESE, UI_ENGLISH, UI_FRENCH};
    AppState app;
    char data_dir[600];
    char *argv[] = {"nTexts.tns", NULL};
    documents = directory;
    CHECK(storage_init(data_dir, sizeof(data_dir)));
    for (unsigned locale = 0; locale < 3; ++locale) {
        for (unsigned action = 0; action < 4; ++action) {
            storage_app_defaults(&app);
            app.locale = locale;
            app.shortcut_hints_disabled = 1;
            CHECK(storage_save_app(&app, data_dir));
            start(events[action], counts[action]);
            CHECK(ntexts_app_main(1, argv) == 0 && key_pos == key_count);
            CHECK(selected_language == languages[locale]);
            CHECK(highlighted(frame_count - 1, labels[locale][action]));
        }
    }
    {
        static const int back[] = {KEY_NSPIRE_ESC, KEY_NSPIRE_ESC};
        char root[600], state_dir[600];
        const char *browse[] = {"0 Browse files", "0浏览文档", "0 Parcourir les fichiers"};
        const uint32_t locales[] = {1, 0, 2};
        for (unsigned language = 0; language < 3; ++language) {
            snprintf(root, sizeof(root), "%s/default-language-%u", directory, language);
            CHECK(mkdir(root, 0777) == 0);
            documents = root;
            os_language = (UiLanguage)language;
            start(back, 2);
            CHECK(ntexts_app_main(1, argv) == 0 && key_pos == key_count);
            CHECK(selected_language == os_language);
            CHECK(highlighted(frame_count - 1, browse[language]));
            CHECK(storage_init(state_dir, sizeof(state_dir)));
            CHECK(storage_load_app(&app, state_dir) && app.locale == locales[language]);
        }
        os_language = UI_ENGLISH;
        documents = directory;
    }
    return 1;
}

static int fatal(void) {
    static const int events[] = {KEY_NSPIRE_RET, KEY_NSPIRE_ESC, KEY_NSPIRE_RIGHT,
        KEY_NSPIRE_DOWN, KEY_NSPIRE_LEFT, KEY_NSPIRE_UP};
    static AppState app;
    storage_app_defaults(&app);
    app.theme = 1;
    debug_set_runtime(gc, &app, SCR_320x240_565);
    debug_install_handlers();
    CHECK(fatal_handler != NULL);
    start(events, sizeof(events) / sizeof(events[0]));
    allow_exhaustion = 1;
    if (!setjmp(exhausted)) {
        fatal_handler(SIGFPE);
        CHECK(0);
    }
    allow_exhaustion = 0;
    CHECK(frame_count == 7 && key_pos == key_count);
    CHECK(same_body(0, 1) && same_body(1, 2) && same_body(2, 3));
    CHECK(text_is(&frames[0].text[1], "Fatal error"));
    CHECK(text_is(&frames[0].text[frames[0].count - 1], "Esc/Enter stay here"));
    CHECK(themed(0, 1, Regular10));
    return 1;
}

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    documents = argv[1];
    if (!messages() || !errors() || !hints(argv[1]) || !inputs() ||
        !list_position() || !settings_position(argv[1]) || !directories(argv[1]) ||
        !reading(argv[1]) || !wrapped_lines(argv[1]) || !home_position(argv[1]) ||
        !home_actions(argv[1]) || !fatal()) return 1;
    puts("nTexts interface tests passed");
    return 0;
}
