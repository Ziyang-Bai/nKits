#define _POSIX_C_SOURCE 200809L
#define main nsee_main
#include "../src/main.c"
#undef main

#include <assert.h>
#include <unistd.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "%s:%d: check failed: %s\n", __func__, __LINE__, #condition); \
        return false; \
    } \
} while (0)

const UiTheme ui_themes[3] = {{0}};
static int choices[2], menu_calls;
static unsigned initial_choices[2];

const char *ui_text(const char *en, const char *zh, const char *fr) {
    (void)zh; (void)fr;
    return en;
}
int ui_menu(UiCanvas *canvas, const char *heading, const char *const *items,
            unsigned count, unsigned selected) {
    (void)canvas; (void)heading; (void)items; (void)count;
    assert(menu_calls < 2);
    initial_choices[menu_calls] = selected;
    return choices[menu_calls++];
}
void ui_canvas_begin(UiCanvas *canvas) { (void)canvas; }
void ui_canvas_end(UiCanvas *canvas) { (void)canvas; }
uint16_t *ui_canvas_pixels(const UiCanvas *canvas) { (void)canvas; return NULL; }
void ui_draw_header(Gc gc, const UiTheme *t, const char *text) { (void)gc; (void)t; (void)text; }
void ui_draw_footer(Gc gc, const UiTheme *t, const char *text) { (void)gc; (void)t; (void)text; }
int ui_line_height(Gc gc, gui_gc_Font font) { (void)gc; (void)font; return 12; }
int ui_draw_paragraph(Gc gc, const char *text, int x, int y, int width, int height,
                      gui_gc_Font font, int color, unsigned first) {
    (void)gc; (void)text; (void)x; (void)y; (void)width; (void)height;
    (void)font; (void)color; (void)first;
    return 1;
}
void lcd_blit(void *pixels, scr_type_t mode) { (void)pixels; (void)mode; }
void wait_no_key_pressed(void) {}
int isKeyPressed(int key) { return key == KEY_NSPIRE_ESC; }
void msleep(unsigned milliseconds) { (void)milliseconds; }
void cfg_register_fileext(const char *extension, const char *program) { (void)extension; (void)program; }
void cfg_open(void) {}
const char *cfg_get(const char *key) { (void)key; return NULL; }
void cfg_close(void) {}

static bool write_file(const char *path, const char *text) {
    FILE *file = fopen(path, "wb");
    if (!file) return false;
    bool ok = fwrite(text, 1, strlen(text), file) == strlen(text);
    return fclose(file) == 0 && ok;
}

static bool configuration(const char *root) {
    App app = {0}, reopened = {0};
    char directory[PATH_SIZE], legacy[PATH_SIZE], target[PATH_SIZE], path[PATH_SIZE];
    char saved[128] = {0};
    struct stat st;
    FILE *file;
    CHECK(join_path(directory, root, "settings") && mkdir(directory, 0777) == 0);
    CHECK(copy_path(app.documents, directory));
    CHECK(join_path(legacy, directory, "nsee.cfg.tns"));
    CHECK(write_file(legacy, "/documents/pictures/old.png.tns"));
    load_last(&app);
    CHECK(!strcmp(app.last, "/documents/pictures/old.png.tns"));
    CHECK(join_path(target, directory, "ndless/nkits/nsee.cfg.tns"));
    CHECK(!strcmp(app.config, target) && stat(legacy, &st) != 0 && errno == ENOENT);
    CHECK(write_file(legacy, "/documents/pictures/stale.jpg"));
    CHECK(copy_path(reopened.documents, directory));
    load_last(&reopened);
    CHECK(!strcmp(reopened.last, app.last));
    save_last(&reopened, "/documents/pictures/new.bmp");
    memset(reopened.last, 0, sizeof(reopened.last));
    load_last(&reopened);
    CHECK(!strcmp(reopened.last, "/documents/pictures/new.bmp"));
    file = fopen(legacy, "rb");
    CHECK(file && fread(saved, 1, sizeof(saved) - 1, file) > 0 && fclose(file) == 0);
    CHECK(!strcmp(saved, "/documents/pictures/stale.jpg"));
    CHECK(remove(legacy) == 0 && remove(target) == 0);
    CHECK(join_path(path, directory, "ndless/nkits") && rmdir(path) == 0);
    CHECK(join_path(path, directory, "ndless") && rmdir(path) == 0);
    CHECK(write_file(path, "blocked"));
    CHECK(write_file(legacy, "/documents/keep.png"));
    memset(&reopened, 0, sizeof(reopened));
    CHECK(copy_path(reopened.documents, directory));
    load_last(&reopened);
    CHECK(!reopened.config[0] && stat(legacy, &st) == 0);
    save_last(&reopened, "/documents/not-saved.png");
    memset(saved, 0, sizeof(saved));
    file = fopen(legacy, "rb");
    CHECK(file && fread(saved, 1, sizeof(saved) - 1, file) > 0 && fclose(file) == 0);
    CHECK(!strcmp(saved, "/documents/keep.png"));
    CHECK(remove(legacy) == 0 && remove(path) == 0 && rmdir(directory) == 0);
    return true;
}

static bool directories(const char *root) {
    App app = {0};
    char directory[PATH_SIZE], path[PATH_SIZE], name[16];
    CHECK(join_path(directory, root, "images") && mkdir(directory, 0777) == 0);
    CHECK(copy_path(app.documents, directory));
    for (unsigned i = 0; i < 12; ++i) {
        snprintf(name, sizeof(name), "D%02u", i);
        CHECK(join_path(path, directory, name) && mkdir(path, 0777) == 0);
    }
    CHECK(join_path(path, directory, "D10/sub") && mkdir(path, 0777) == 0);
    CHECK(copy_path(app.directory, path));
    load_directory(&app);
    go_parent(&app);
    CHECK(!strcmp(base_name(app.directory), "D10"));
    CHECK(app.selected == 1 && !strcmp(app.entries[0].name, "sub"));
    go_parent(&app);
    CHECK(!strcmp(app.directory, directory));
    CHECK(app.selected == 10 && app.top == 3);
    CHECK(!strcmp(app.entries[app.selected].name, "D10"));
    go_parent(&app);
    CHECK(app.selected == 10 && app.top == 3);
    free(app.entries);
    CHECK(rmdir(path) == 0);
    for (unsigned i = 0; i < 12; ++i) {
        snprintf(name, sizeof(name), "D%02u", i);
        CHECK(join_path(path, directory, name) && rmdir(path) == 0);
    }
    CHECK(rmdir(directory) == 0);
    return true;
}

static bool menus(void) {
    App app = {0};
    Image image = {NULL, 320, 240};
    View view = {1, 160, 120, false};
    app.selected = 10;
    app.top = 3;
    choices[0] = 1;
    choices[1] = -1;
    menu_calls = 0;
    CHECK(browser_menu(&app));
    CHECK(menu_calls == 2 && initial_choices[0] == 5 && initial_choices[1] == 1);
    CHECK(app.selected == 10 && app.top == 3);
    choices[0] = 6;
    menu_calls = 0;
    CHECK(view_menu(&app, &image, &view) == 0);
    CHECK(menu_calls == 2 && initial_choices[0] == 8 && initial_choices[1] == 6);
    return true;
}

int main(void) {
    char root[] = "/tmp/nsee-browser-XXXXXX";
    if (!mkdtemp(root)) return 1;
    if (!configuration(root) || !directories(root) || !menus() || rmdir(root)) return 1;
    puts("nSee browser tests passed");
    return 0;
}
