#include "ui.h"
#include "common/ui.h"
#include "common/editor_symbols.h"
#include <libndls.h>
#ifdef TEST_LEGACY
#include <nspireio/nspireio.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define CHECK(value) do { if (!(value)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #value); exit(1); } } while (0)

static char documents[] = "/tmp/nkits-browser-XXXXXX";
typedef struct { const t_key *key; unsigned ms; } KeyStep;
static KeyStep keys[32];
static size_t key_count, key_index;
static unsigned menu_calls;
static unsigned input_calls;
static bool cancel_path, home_menu;
static UiLanguage language;

const UiTheme ui_themes[3] = {{0}};
const uint16_t ui_folder_bitmap[UI_FOLDER_HEIGHT] = {0};
const char *get_documents_dir(void) { return documents; }

static void press(const t_key *key, unsigned ms) {
    CHECK(key_count + 2 <= sizeof(keys) / sizeof(keys[0]));
    keys[key_count++] = (KeyStep){NULL, 20};
    keys[key_count++] = (KeyStep){key, ms};
}

#undef isKeyPressed
bool isKeyPressed(const t_key *key) {
    CHECK(key_index < key_count);
    return keys[key_index].key && key->id == keys[key_index].key->id;
}
void wait_no_key_pressed(void) {
    if (key_index < key_count && keys[key_index].key) ++key_index;
}
void msleep(unsigned milliseconds) {
    CHECK(milliseconds);
    while (milliseconds) {
        CHECK(key_index < key_count);
        KeyStep *step = &keys[key_index];
        unsigned elapsed = milliseconds < step->ms ? milliseconds : step->ms;
        milliseconds -= elapsed;
        step->ms -= elapsed;
        if (!step->ms) ++key_index;
    }
}
const char *ui_text(const char *english, const char *chinese, const char *french) {
    return language == UI_CHINESE ? chinese : language == UI_FRENCH ? french : english;
}
void ui_message(const char *title, const char *body) { fprintf(stderr, "%s: %s\n", title, body); CHECK(false); }
UiLanguage ui_language_init(void) { return language; }
void ui_information(const char *program, const char *description, const char *const help[][3], unsigned count, const char *license, bool about) {
    (void)program; (void)description; (void)help; (void)count; (void)license; (void)about;
}
void association_show(const char *extension) { (void)extension; }
void settings_show(void) {}
bool ui_input_text(const char *title, const char *label, const char *initial, char *output, size_t capacity) {
    (void)title; (void)label; (void)initial; (void)output; (void)capacity;
    ++input_calls;
    return false;
}
int ui_menu(UiCanvas *canvas, const char *heading, const char *const *items, unsigned count, unsigned selected) {
    (void)canvas; (void)heading;
    if (home_menu) {
#ifdef TEST_NHEX
#ifdef TEST_LEGACY
        CHECK(!strcmp(items[count - 1], ui_text("Exit nHex-Legacy", "退出 nHex-Legacy", "Quitter nHex-Legacy")));
#else
        CHECK(!strcmp(items[count - 1], ui_text("Exit nHex", "退出 nHex", "Quitter nHex")));
#endif
#else
#ifdef TEST_LEGACY
        CHECK(!strcmp(items[count - 1], ui_text("Exit nEdit-Legacy", "退出 nEdit-Legacy", "Quitter nEdit-Legacy")));
#else
        CHECK(!strcmp(items[count - 1], ui_text("Exit nEdit", "退出 nEdit", "Quitter nEdit")));
#endif
#endif
        return (int)count - 1;
    }
    CHECK(!strcmp(items[count - 1], ui_text("Cancel", "取消", "Annuler")));
    if (cancel_path) {
        CHECK(selected == (menu_calls ? 1u : 0u));
        return menu_calls++ < 2 ? 1 : -1;
    }
    CHECK(selected == 0);
    return menu_calls++ ? -1 : 0;
}
bool ui_canvas_open(UiCanvas *canvas) { canvas->gc = (Gc)1; return true; }
void ui_canvas_close(UiCanvas *canvas) { (void)canvas; }
void ui_canvas_begin(UiCanvas *canvas) { (void)canvas; }
void ui_canvas_end(UiCanvas *canvas) { (void)canvas; }
uint16_t *ui_canvas_pixels(const UiCanvas *canvas) { (void)canvas; return NULL; }
void lcd_blit(void *buffer, int mode) { (void)buffer; (void)mode; }
void ui_draw_header(Gc gc, const UiTheme *theme, const char *title) { (void)gc; (void)theme; (void)title; }
void ui_draw_footer(Gc gc, const UiTheme *theme, const char *text) { (void)gc; (void)theme; (void)text; }
void ui_draw_row_text(Gc gc, const char *text, int x, int y, int width, gui_gc_Font font, int color) {
    (void)gc; (void)text; (void)x; (void)y; (void)width; (void)font; (void)color;
}
void ui_draw_file_row(Gc gc, const UiTheme *theme, int y, const char *name, bool directory, bool selected) {
    (void)gc; (void)theme; (void)y; (void)name; (void)directory; (void)selected;
}
#ifdef TEST_LEGACY
bool nio_scrbuf_init(void) { return true; }
void nio_scrbuf_clear(void) {}
void nio_scrbuf_free(void) {}
void nio_vram_draw(void) {}
void nio_vram_fill(unsigned x, unsigned y, unsigned width, unsigned height, unsigned color) {
    (void)x; (void)y; (void)width; (void)height; (void)color;
}
void nio_vram_pixel_puts(int x, int y, const char *text, int background, int foreground) {
    (void)x; (void)y; (void)text; (void)background; (void)foreground;
}
#endif

#ifndef TEST_NHEX
void ui_fill(Gc gc, int x, int y, int width, int height, int color) {
    (void)gc; (void)x; (void)y; (void)width; (void)height; (void)color;
}
void ui_draw_u16(Gc gc, const uint16_t *text, int x, int y, gui_gc_Font font, int color) {
    (void)gc; (void)text; (void)x; (void)y; (void)font; (void)color;
}
#ifndef TEST_LEGACY
void gui_gc_setFont(Gc gc, gui_gc_Font font) { (void)gc; (void)font; }
void gui_gc_setColorRGB(Gc gc, int red, int green, int blue) {
    (void)gc; (void)red; (void)green; (void)blue;
}
void gui_gc_drawString(Gc gc, char *text, int x, int y, gui_gc_StringMode mode) {
    (void)gc; (void)text; (void)x; (void)y; (void)mode;
}
void gui_gc_clipRect(Gc gc, int x, int y, int width, int height, gui_gc_ClipRectOp op) {
    (void)gc; (void)x; (void)y; (void)width; (void)height; (void)op;
}
#endif

static void test_symbols(Ui *ui) {
    key_count = key_index = 0;
    press(&KEY_NSPIRE_RIGHT, 490);
    press(&KEY_NSPIRE_RET, 700);
    CHECK(ui_choose_symbol(ui) == '$' && key_index == key_count);
    press(&KEY_NSPIRE_TAB, 410);
    press(&KEY_NSPIRE_DOWN, 410);
    press(&KEY_NSPIRE_CLICK, 700);
    CHECK(ui_choose_symbol(ui) == 0x039e && key_index == key_count);
    press(&KEY_NSPIRE_LEFT, 490);
    press(&KEY_NSPIRE_ESC, 700);
    CHECK(ui_choose_symbol(ui) == 0 && key_index == key_count);
    press(&KEY_NSPIRE_RIGHT, 490);
    press(&KEY_NSPIRE_ENTER, 500);
    CHECK(editor_symbol(SYMBOL_CONSTANTS, false) == 0x212f);
    press(&KEY_NSPIRE_DOWN, 100);
    press(&KEY_NSPIRE_CLICK, 100);
    CHECK(editor_symbol(SYMBOL_PUNCT, false) == '"');
    press(&KEY_NSPIRE_DOWN, 100);
    press(&KEY_NSPIRE_ENTER, 100);
    CHECK(editor_symbol(SYMBOL_RELATIONS, false) == 0x2265);
    press(&KEY_NSPIRE_LEFT, 100);
    press(&KEY_NSPIRE_ENTER, 100);
    CHECK(editor_symbol(SYMBOL_ASCII, false) == '~');
    press(&KEY_NSPIRE_ESC, 100);
    CHECK(!editor_template(TEMPLATE_TRIG));
    key_count = key_index = 0;
    press(&KEY_NSPIRE_ENTER, 100);
    CHECK(editor_symbol(SYMBOL_PUNCT, true) == 0xff1f);
    press(&KEY_NSPIRE_ENTER, 100);
    CHECK(editor_symbol(SYMBOL_CHINESE_PUNCT, false) == 0xff0c);
    press(&KEY_NSPIRE_DOWN, 100);
    press(&KEY_NSPIRE_ENTER, 100);
    CHECK(editor_symbol(SYMBOL_CHINESE_PUNCT, true) == 0xff06);
    press(&KEY_NSPIRE_ESC, 100);
    CHECK(!editor_symbol(SYMBOL_CHINESE_PUNCT, true));
    ui->full_width = true;
    press(&KEY_NSPIRE_ENTER, 100);
    CHECK(ui_choose_symbol(ui) == 0xff01);
}
#endif

int main(void) {
    char parent[512], child[512], other[512], file_path[512];
    Ui ui = {0};
    bool create = true;
    char *chosen;
    FILE *file;
    CHECK(mkdtemp(documents));
    CHECK(snprintf(parent, sizeof(parent), "%s/z-parent", documents) > 0);
    CHECK(snprintf(child, sizeof(child), "%s/z-child", parent) > 0);
    CHECK(snprintf(file_path, sizeof(file_path), "%s/chosen.txt", child) > 0);
    CHECK(mkdir(parent, 0700) == 0 && mkdir(child, 0700) == 0);
    CHECK(snprintf(other, sizeof(other), "%s/a-other", parent) > 0);
    CHECK(mkdir(other, 0700) == 0);
    for (unsigned i = 0; i < 24; ++i) {
        CHECK(snprintf(other, sizeof(other), "%s/a%02u", documents, i) > 0);
        CHECK(mkdir(other, 0700) == 0);
    }
    file = fopen(file_path, "wb");
    CHECK(file && fclose(file) == 0);
    press(&KEY_NSPIRE_ESC, 700);
    press(&KEY_NSPIRE_RET, 700);
    press(&KEY_NSPIRE_ESC, 50);
    press(&KEY_NSPIRE_ESC, 50);
    press(&KEY_NSPIRE_RET, 50);
    press(&KEY_NSPIRE_DOWN, 50);
    press(&KEY_NSPIRE_RET, 50);
    press(&KEY_NSPIRE_RET, 50);
    ui.initialized = true;
    chosen = ui_choose_file(&ui, child, &create, false);
    CHECK(chosen && !strcmp(chosen, file_path));
    CHECK(!create && key_index == key_count);
    free(chosen);

    key_count = key_index = 0;
    menu_calls = 0;
    /* Three steps up from the first row, then two separate presses back down. */
    press(&KEY_NSPIRE_UP, 490);
    press(&KEY_NSPIRE_DOWN, 390);
    press(&KEY_NSPIRE_DOWN, 50);
    press(&KEY_NSPIRE_ENTER, 700);
    press(&KEY_NSPIRE_DOWN, 50);
    press(&KEY_NSPIRE_CLICK, 700);
    press(&KEY_NSPIRE_RET, 700);
    chosen = ui_choose_file(&ui, documents, &create, false);
    CHECK(chosen && !strcmp(chosen, file_path));
    CHECK(!create && key_index == key_count);
    free(chosen);
#ifndef TEST_NHEX
    test_symbols(&ui);
#endif
    key_count = key_index = 0;
    menu_calls = input_calls = 0;
    cancel_path = true;
    chosen = ui_choose_file(&ui, child, &create, false);
    CHECK(!chosen && input_calls == 2 && key_index == key_count);
    home_menu = true;
    for (language = UI_ENGLISH; language <= UI_FRENCH; ++language) {
        chosen = ui_choose_file(&ui, child, &create, true);
        CHECK(!chosen && !create && input_calls == 2);
    }
    CHECK(remove(file_path) == 0 && rmdir(child) == 0);
    CHECK(snprintf(other, sizeof(other), "%s/a-other", parent) > 0);
    CHECK(rmdir(other) == 0 && rmdir(parent) == 0);
    for (unsigned i = 0; i < 24; ++i) {
        CHECK(snprintf(other, sizeof(other), "%s/a%02u", documents, i) > 0);
        CHECK(rmdir(other) == 0);
    }
    CHECK(rmdir(documents) == 0);
    puts("PASS browser: nested parent focus, held navigation and single opens");
    return 0;
}
