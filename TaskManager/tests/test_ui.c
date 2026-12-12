#include "../src/ui.c"
#include "common/tests/canvas/keys.h"

static unsigned lists, prompts, page;
static Object tasks[20];

int native_list(ObjectKind kind, Object **objects, unsigned *count) {
    assert(kind == OBJECT_TASK);
    ++lists;
    if (!*objects) *objects = malloc(sizeof(tasks));
    assert(*objects);
    memcpy(*objects, tasks, sizeof(tasks));
    *count = sizeof(tasks) / sizeof(*tasks);
    return 0;
}

int native_info(ObjectKind kind, uintptr_t address, Object *object) {
    assert(kind == OBJECT_TASK && address == 12);
    *object = tasks[address - 1];
    return 0;
}

uintptr_t native_current(void) { return 0; }
int native_action(const Object *object) { (void)object; abort(); }

const UiTheme ui_themes[3] = {{0}};
const char *ui_text(const char *en, const char *zh, const char *fr) {
    (void)zh; (void)fr; return en;
}
const char *ui_error(const char *error) { return error; }
void ui_message(const char *heading, const char *body) { (void)heading; (void)body; abort(); }
int ui_confirm(const char *heading, const char *body, const char *first, const char *second) {
    (void)heading; (void)body; (void)first; (void)second;
    assert(page == 4 && test_key_pressed(KEY_NSPIRE_ESC));
    ++prompts;
    return 2;
}

void ui_canvas_begin(UiCanvas *view) { (void)view; }
void ui_canvas_end(UiCanvas *view) { (void)view; }
uint16_t *ui_canvas_pixels(const UiCanvas *view) { (void)view; return NULL; }
void lcd_blit(void *pixels, int mode) { (void)pixels; (void)mode; }
void ui_draw_header(Gc gc, const UiTheme *style, const char *heading) {
    (void)gc; (void)style; (void)heading;
}
void ui_draw_footer(Gc gc, const UiTheme *style, const char *body) {
    (void)gc; (void)style; (void)body;
}
void ui_fill(Gc gc, int x, int y, int w, int h, int color) {
    (void)gc; (void)x; (void)y; (void)w; (void)h; (void)color;
}
void ui_draw_row_text(Gc gc, const char *line, int x, int y, int w, gui_gc_Font font, int color) {
    (void)gc; (void)x; (void)w; (void)font; (void)color;
    if (y == UI_LIST_Y && !strncmp(line, "Page ", 5)) assert(sscanf(line, "Page %u/", &page) == 1);
}

int main(void) {
    for (unsigned i = 0; i < sizeof(tasks) / sizeof(*tasks); ++i) tasks[i].address = i + 1;
    const TestKey script[] = {
        {KEY_NSPIRE_DOWN.id, 500}, {KEY_NSPIRE_RIGHT.id, 420},
        {KEY_NSPIRE_R.id, 600}, {KEY_NSPIRE_ENTER.id, 600},
        {KEY_NSPIRE_RIGHT.id, 500}, {KEY_NSPIRE_R.id, 600},
        {KEY_NSPIRE_1.id, 600}, {KEY_NSPIRE_ESC.id, 600},
        {KEY_NSPIRE_ESC.id, 600}, {KEY_NSPIRE_ESC.id, 600}
    };
    set_keys(script, sizeof(script) / sizeof(*script));
    listing(OBJECT_TASK);
    assert(key_index == key_count && prompts == 1 && lists == 3);
    return 0;
}
