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
static int choices[4], menu_calls;
static unsigned initial_choices[4];
static UiLanguage language;
static const char *documents;
static const char *menu_exit;
static char selected_name[256];
static uint16_t screen[UI_WIDTH * UI_HEIGHT];
static uint64_t keys[128];
static unsigned key_count = 1, key_pos, key_ms;

#define KEY(name) (UINT64_C(1) << KEY_NSPIRE_##name)

static void hold(uint64_t pressed, unsigned milliseconds) {
    for (unsigned ms = 0; ms < milliseconds; ms += 25) {
        assert(key_count + 1 < sizeof(keys) / sizeof(keys[0]));
        keys[key_count++] = pressed;
    }
    keys[key_count++] = 0;
}

const char *ui_text(const char *en, const char *zh, const char *fr) {
    return language == UI_CHINESE ? zh : language == UI_FRENCH ? fr : en;
}
int ui_menu(UiCanvas *canvas, const char *heading, const char *const *items,
            unsigned count, unsigned selected) {
    (void)canvas; (void)heading;
    assert(menu_calls < 4);
    menu_exit = items[count - 1];
    initial_choices[menu_calls] = selected;
    return choices[menu_calls++];
}
void ui_information(const char *program, const char *description,
                    const char *const help[][3], unsigned count,
                    const char *license, bool about) {
    (void)program; (void)description; (void)help; (void)count; (void)license; (void)about;
}
UiLanguage ui_language_init(void) { return language = UI_ENGLISH; }
bool nl_isstartup(void) { return false; }
const char *get_documents_dir(void) { return documents; }
int lcd_init(scr_type_t mode) { (void)mode; return 1; }
void show_msgbox(const char *heading, const char *body) { (void)heading; (void)body; }
bool ui_canvas_open(UiCanvas *canvas) { (void)canvas; return true; }
void ui_canvas_close(UiCanvas *canvas) { (void)canvas; }
void ui_canvas_begin(UiCanvas *canvas) { (void)canvas; }
void ui_canvas_end(UiCanvas *canvas) { (void)canvas; }
uint16_t *ui_canvas_pixels(const UiCanvas *canvas) { (void)canvas; return screen; }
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
void wait_no_key_pressed(void) {
    while (key_pos < key_count && keys[key_pos]) ++key_pos;
}
int isKeyPressed(int key) {
    assert(key_pos < key_count);
    return (keys[key_pos] & (UINT64_C(1) << key)) != 0;
}
void msleep(unsigned milliseconds) {
    key_ms += milliseconds;
    key_pos += key_ms / 25;
    key_ms %= 25;
}
void cfg_register_fileext(const char *extension, const char *program) { (void)extension; (void)program; }
void cfg_open(void) {}
const char *cfg_get(const char *key) { (void)key; return NULL; }
void cfg_close(void) {}
void ui_draw_row_text(Gc gc, const char *text, int x, int y, int width, gui_gc_Font font, int color) {
    (void)gc; (void)text; (void)x; (void)y; (void)width; (void)font; (void)color;
}
void ui_draw_file_row(Gc gc, const UiTheme *t, int y, const char *name, bool directory, bool selected) {
    (void)gc; (void)t; (void)y; (void)directory;
    if (selected) snprintf(selected_name, sizeof(selected_name), "%s", name);
}
int ui_draw_wrapped(Gc gc, const char *text, int x, int y, int width, gui_gc_Font font, int color) {
    (void)gc; (void)text; (void)x; (void)y; (void)width; (void)font; (void)color;
    return 1;
}
void ui_fill(Gc gc, int x, int y, int width, int height, int color) {
    (void)gc; (void)x; (void)y; (void)width; (void)height; (void)color;
}
int touchpad_scan(touchpad_report_t *report) { (void)report; return 1; }
bool image_load(Image *image, const char *path, const char **error) {
    static uint16_t pixel;
    (void)path; (void)error;
    *image = (Image){&pixel, 1, 1};
    return true;
}
void image_free(Image *image) { (void)image; }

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
    choices[0] = 0;
    choices[1] = 5;
    menu_calls = 0;
    hold(KEY(ESC), 25);
    home(&app);
    CHECK(menu_calls == 2 && initial_choices[1] == 0);
    CHECK(!strcmp(app.directory, directory) && app.selected == 10 && app.top == 3);
    CHECK(!strcmp(selected_name, "D10"));
    hold(KEY(2), 450);
    hold(KEY(DOWN), 100);
    hold(KEY(ESC), 25);
    browser(&app);
    CHECK(app.selected == 1 && app.top == 0 && !strcmp(selected_name, "D01"));
    free(app.entries);
    CHECK(rmdir(path) == 0);
    for (unsigned i = 0; i < 12; ++i) {
        snprintf(name, sizeof(name), "D%02u", i);
        CHECK(join_path(path, directory, name) && rmdir(path) == 0);
    }
    CHECK(rmdir(directory) == 0);
    return true;
}

static bool navigation(void) {
    Entry entries[] = {{"a.png", false}, {"b.png", false}, {"c.png", false}, {"d.png", false}};
    App app = {.entries = entries, .count = 4};
    uint16_t line[2400];
    Image image = {line, 2400, 1};
    CHECK(copy_path(app.documents, "/") && copy_path(app.directory, "/"));
    hold(KEY(RP), 450);
    hold(KEY(ESC), 25);
    browse_images(&app, 0);
    CHECK(app.selected == 2 && !strcmp(app.last, "/c.png"));
    hold(KEY(RP), 450);
    hold(KEY(ESC), 25);
    hold(KEY(LP), 25);
    hold(KEY(ESC), 25);
    browse_images(&app, 2);
    CHECK(app.selected == 2 && !strcmp(app.last, "/c.png"));

    for (unsigned x = 0; x < 2400; ++x) line[x] = x;
    hold(KEY(ENTER), 25);
    hold(KEY(5) | KEY(RIGHT), 450);
    hold(KEY(ESC), 25);
    CHECK(!view_image(&app, &image, "wide.png", false, false, &(KeyRepeat){0}));
    CHECK(screen[(VIEW_TOP + VIEW_HEIGHT / 2 - 1) * UI_WIDTH + UI_WIDTH / 2] == 1200 + 2 * UI_WIDTH);
    return true;
}

static bool image_exit(const char *root) {
    App app = {0};
    char a[PATH_SIZE], b[PATH_SIZE], path[PATH_SIZE];
    char *argv[] = {"nsee.tns", a, NULL};
    documents = root;
    CHECK(copy_path(app.documents, root));
    CHECK(join_path(a, root, "a.png.tns") && write_file(a, "a"));
    CHECK(join_path(b, root, "b.png.tns") && write_file(b, "b"));

    menu_calls = 0;
    hold(KEY(RP), 25);
    hold(KEY(ESC), 25);
    CHECK(nsee_main(2, argv) == 0 && menu_calls == 0);
    load_last(&app);
    CHECK(!strcmp(app.last, b));

    argv[1] = "not-an-image.txt.tns";
    hold(KEY(ESC), 25);
    CHECK(nsee_main(2, argv) == 0 && menu_calls == 0);
    argv[1] = a;
    choices[0] = 1;
    choices[1] = 5;
    hold(KEY(ESC), 25);
    CHECK(nsee_main(1, argv) == 0 && menu_calls == 2 && initial_choices[1] == 1);

    menu_calls = 0;
    choices[0] = 0;
    hold(KEY(DOWN), 25);
    hold(KEY(ENTER), 25);
    hold(KEY(ESC), 25);
    CHECK(nsee_main(1, argv) == 0 && menu_calls == 2 && initial_choices[1] == 0);
    load_last(&app);
    CHECK(!strcmp(app.last, a));

    menu_calls = 0;
    choices[0] = 7;
    selected_name[0] = 0;
    hold(KEY(MENU), 25);
    hold(KEY(ESC), 25);
    CHECK(nsee_main(2, argv) == 0 && menu_calls == 2);
    CHECK(!strcmp(selected_name, "a.png.tns"));

    CHECK(remove(a) == 0 && remove(b) == 0 && remove(app.config) == 0);
    CHECK(join_path(path, root, "ndless/nkits") && rmdir(path) == 0);
    CHECK(join_path(path, root, "ndless") && rmdir(path) == 0);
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

static bool homes(void) {
    const char *exits[] = {"Exit", "退出", "Quitter"};
    App app = {0};
    for (unsigned i = 0; i < 3; ++i) {
        language = (UiLanguage)i;
        choices[0] = 2;
        choices[1] = 4;
        choices[2] = 5;
        menu_calls = 0;
        home(&app);
        CHECK(menu_calls == 3 && initial_choices[0] == 0 &&
              initial_choices[1] == 2 && initial_choices[2] == 4);
        CHECK(!strcmp(menu_exit, exits[i]));
        choices[0] = -1;
        menu_calls = 0;
        home(&app);
        CHECK(menu_calls == 1);
    }
    return true;
}

int main(void) {
    char root[] = "/tmp/nsee-browser-XXXXXX";
    if (!mkdtemp(root)) return 1;
    if (!configuration(root) || !directories(root) || !navigation() ||
        !image_exit(root) || !menus() || !homes() || rmdir(root)) return 1;
    puts("nSee browser tests passed");
    return 0;
}
