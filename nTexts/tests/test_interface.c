#include "interface.h"
#include "app_strings.h"
#include "../common/ui.h"

#include <assert.h>
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
static unsigned key_count, key_pos;
static int key_held, allow_exhaustion;
static jmp_buf exhausted;
static void (*fatal_handler)(int);
static int input_accepted;
static uint16_t input_value[16];
static int gc_token;
static Gc gc = &gc_token;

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
    if (key_pos == key_count) {
        if (allow_exhaustion) longjmp(exhausted, 1);
        fprintf(stderr, "interface did not return after %u keys\n", key_count);
        abort();
    }
    if (keys[key_pos] != key) return 0;
    key_held = 1;
    return 1;
}
int any_key_pressed(void) {
    if (key_held) { ++key_pos; key_held = 0; }
    return 0;
}
void msleep(unsigned milliseconds) { (void)milliseconds; }
unsigned nl_ndless_rev(void) { return 123; }
unsigned nl_hwsubtype(void) { return 7; }
const char *get_documents_dir(void) { return "."; }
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

static void start(const int *events, unsigned count) {
    assert(count <= sizeof(keys) / sizeof(keys[0]));
    memcpy(keys, events, count * sizeof(keys[0]));
    key_count = count;
    key_pos = frame_count = 0;
    key_held = allow_exhaustion = 0;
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

static int usage(void) {
    static const int events[] = {KEY_NSPIRE_DOWN, KEY_NSPIRE_DOWN, KEY_NSPIRE_RIGHT,
        KEY_NSPIRE_DOWN, KEY_NSPIRE_LEFT, KEY_NSPIRE_LEFT, KEY_NSPIRE_RIGHT,
        KEY_NSPIRE_RIGHT, KEY_NSPIRE_RIGHT, KEY_NSPIRE_RIGHT, KEY_NSPIRE_DOWN,
        KEY_NSPIRE_LEFT, KEY_NSPIRE_ESC};
    static const int pages[] = {0, 0, 0, 1, 1, 0, 0, 1, 2, 3, 3, 3, 2};
    static const char *titles[] = {"Home and reading", "Search and bookmarks",
        "Go to and settings", "Shortcut hints"};
    AppState app;
    storage_app_defaults(&app);
    app.theme = 1;
    start(events, sizeof(events) / sizeof(events[0]));
    char_width = 12;
    usage_page(gc, &app);
    CHECK(frame_count == 13 && key_pos == key_count);
    for (unsigned i = 0; i < frame_count; ++i) {
        CHECK(themed(i, 1, Regular9));
        CHECK(text_is(&frames[i].text[0], titles[pages[i]]));
    }
    CHECK(!same_body(0, 1) && !same_body(1, 2));
    CHECK(same_body(0, 5) && same_body(0, 6));
    CHECK(same_body(3, 7) && !same_body(3, 4));
    CHECK(same_body(8, 12) && same_body(9, 10));
    return 1;
}

static int hints(const char *directory) {
    static const int events[] = {KEY_NSPIRE_LEFT, KEY_NSPIRE_RIGHT, KEY_NSPIRE_DOWN,
        KEY_NSPIRE_DOWN, KEY_NSPIRE_RIGHT, KEY_NSPIRE_DOWN, KEY_NSPIRE_UP,
        KEY_NSPIRE_LEFT, KEY_NSPIRE_ESC};
    static const char *first[] = {"Up/Down: select a book or action", "Up/Down: select a book or action",
        "Enter: open selection, resume reading", "0: browse Documents", "(-): open settings",
        "H: open shortcut hints", "H: open shortcut hints", "(-): open settings", "0: browse Documents"};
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
        CHECK(themed(i, 2, Regular9));
        CHECK(text_is(&frames[i].text[1], first[i]));
    }
    CHECK(frames[0].count == 10 && frames[5].count == 9);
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
    start(fail, 2);
    CHECK(shortcut_hints(gc, &app, bad_directory, SHORTCUT_HOME, 0, 1) == 1);
    CHECK(frame_count == 2 && key_pos == 2 && app.shortcut_hints_disabled == 0);
    CHECK(text_is(&frames[1].text[1], "An error occurred"));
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
    if (!messages() || !errors() || !usage() || !hints(argv[1]) || !inputs() || !fatal()) return 1;
    puts("nTexts interface tests passed");
    return 0;
}
