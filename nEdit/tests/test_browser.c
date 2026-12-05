#include "ui.h"
#include "common/ui.h"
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
static const t_key *keys[32];
static size_t key_count, key_index;
static bool key_used;
static unsigned menu_calls;
static unsigned input_calls;
static bool cancel_path;

const UiTheme ui_themes[3] = {{0}};
const uint16_t ui_folder_bitmap[UI_FOLDER_HEIGHT] = {0};
const char *get_documents_dir(void) { return documents; }

#undef isKeyPressed
bool isKeyPressed(const t_key *key) {
    CHECK(key_index < key_count);
    if (key->id != keys[key_index]->id) return false;
    key_used = true;
    return true;
}
void wait_no_key_pressed(void) { if (key_used) { ++key_index; key_used = false; } }
void msleep(unsigned milliseconds) { (void)milliseconds; CHECK(false); }
const char *ui_text(const char *english, const char *chinese, const char *french) {
    (void)chinese; (void)french; return english;
}
void ui_message(const char *title, const char *body) { fprintf(stderr, "%s: %s\n", title, body); CHECK(false); }
void association_show(const char *extension) { (void)extension; }
void settings_show(void) {}
bool ui_input_text(const char *title, const char *label, const char *initial, char *output, size_t capacity) {
    (void)title; (void)label; (void)initial; (void)output; (void)capacity;
    ++input_calls;
    return false;
}
int ui_menu(UiCanvas *canvas, const char *heading, const char *const *items, unsigned count, unsigned selected) {
    (void)canvas; (void)heading; (void)items; (void)count;
    if (cancel_path) {
        CHECK(selected == (menu_calls ? 1u : 0u));
        return menu_calls++ < 2 ? 1 : -1;
    }
    CHECK(selected == 0);
    return menu_calls++ ? -1 : 0;
}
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
#ifdef TEST_LEGACY
    keys[key_count++] = &KEY_NSPIRE_RET;
#endif
    keys[key_count++] = &KEY_NSPIRE_ESC;
    keys[key_count++] = &KEY_NSPIRE_RET;
    keys[key_count++] = &KEY_NSPIRE_ESC;
    keys[key_count++] = &KEY_NSPIRE_ESC;
    keys[key_count++] = &KEY_NSPIRE_RET;
    keys[key_count++] = &KEY_NSPIRE_DOWN;
    keys[key_count++] = &KEY_NSPIRE_RET;
    keys[key_count++] = &KEY_NSPIRE_RET;
    ui.initialized = true;
#ifdef TEST_NHEX
    chosen = ui_choose_file(&ui, child, &create);
#else
    chosen = ui_choose_file(&ui, child, &create, false);
#endif
    CHECK(chosen && !strcmp(chosen, file_path));
    CHECK(!create && key_index == key_count);
    free(chosen);
    key_count = key_index = 0;
    menu_calls = input_calls = 0;
    cancel_path = true;
#ifdef TEST_LEGACY
    keys[key_count++] = &KEY_NSPIRE_2;
    keys[key_count++] = &KEY_NSPIRE_RET;
    keys[key_count++] = &KEY_NSPIRE_ESC;
#endif
#ifdef TEST_NHEX
    chosen = ui_choose_file(&ui, child, &create);
#else
    chosen = ui_choose_file(&ui, child, &create, false);
#endif
    CHECK(!chosen && input_calls == 2 && key_index == key_count);
    CHECK(remove(file_path) == 0 && rmdir(child) == 0);
    CHECK(snprintf(other, sizeof(other), "%s/a-other", parent) > 0);
    CHECK(rmdir(other) == 0 && rmdir(parent) == 0);
    for (unsigned i = 0; i < 24; ++i) {
        CHECK(snprintf(other, sizeof(other), "%s/a%02u", documents, i) > 0);
        CHECK(rmdir(other) == 0);
    }
    CHECK(rmdir(documents) == 0);
    puts("PASS browser: nested parent focus, including scrolled ancestors");
    return 0;
}
