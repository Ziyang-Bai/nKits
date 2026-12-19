#include <libndls.h>
struct s_ns_event { unsigned short type; };
#include "../src/quick.c"
#include "../../common/tests/canvas/keys.h"

#include <assert.h>
#include <unistd.h>

static char root[] = "/tmp/nconfig-quick-XXXXXX";
static unsigned mask, launches, errors;
static Launcher *running;
static ResidentTick refresh;
static ResidentEvent dispatch;
static void (*action)(void *, unsigned, unsigned);
static const char *pick, *command;
static char selected_row[FILENAME_MAX];
static int confirm;
static UiLanguage language;

const UiTheme ui_themes[3] = {{0}};
const char *get_documents_dir(void) { return root; }
const char *ui_text(const char *en, const char *zh, const char *fr) {
    return language == UI_CHINESE ? zh : language == UI_FRENCH ? fr : en;
}
unsigned resident_lock(void) { unsigned old = mask; mask |= 0xc0; return old; }
void resident_unlock(unsigned value) { mask = value; }
void *resident_install(uint32_t id, const char *build, void *data, size_t size,
                       ResidentTick draw, ResidentEvent event, bool *fresh, const char **error) {
    (void)id; (void)build; (void)size;
    *error = NULL;
    *fresh = !running;
    if (*fresh) { running = data; refresh = draw; dispatch = event; }
    return running;
}

bool settings_menu(SettingsMenu *menu, SettingsItem item, bool enabled,
                   void (*callback)(void *, unsigned, unsigned), const char **error) {
    assert(item == SETTINGS_LAUNCHER);
    menu->enabled = enabled;
    action = callback;
    *error = NULL;
    return true;
}

void documents_launch_tools(void) { assert(mask == 0x13); ++launches; }
void nconfig_error(const char *error) { assert(error && *error); ++errors; }
bool nconfig_pick_file(char *path) {
    if (!pick) return false;
    strcpy(path, pick);
    pick = NULL;
    return true;
}
bool nconfig_pick_in(const char *folder, char *path) {
    assert(pick && files_within(pick, folder));
    return nconfig_pick_file(path);
}
bool ui_canvas_open(UiCanvas *canvas) { memset(canvas, 0, sizeof(*canvas)); return true; }
void ui_canvas_close(UiCanvas *canvas) { (void)canvas; }
void ui_canvas_begin(UiCanvas *canvas) { (void)canvas; selected_row[0] = '\0'; }
void ui_canvas_end(UiCanvas *canvas) { (void)canvas; }
uint16_t *ui_canvas_pixels(const UiCanvas *canvas) { (void)canvas; return NULL; }
void ui_draw_header(Gc gc, const UiTheme *theme, const char *text) {
    (void)gc; (void)theme; (void)text;
}
void ui_draw_footer(Gc gc, const UiTheme *theme, const char *text) {
    (void)gc; (void)theme; (void)text;
}
void ui_draw_row_text(Gc gc, const char *text, int x, int y, int width, gui_gc_Font font, int color) {
    (void)gc; (void)text; (void)x; (void)y; (void)width; (void)font; (void)color;
}
void ui_draw_row(Gc gc, const UiTheme *theme, int y, const char *text, bool selected) {
    (void)gc; (void)theme; (void)y;
    if (selected) strcpy(selected_row, text);
}
void lcd_blit(void *pixels, int mode) { (void)pixels; (void)mode; }
void ui_message(const char *title, const char *body) { (void)title; (void)body; }
int ui_confirm(const char *title, const char *body, const char *first, const char *second) {
    (void)title; (void)body; (void)first; (void)second;
    return confirm;
}
int ui_menu(UiCanvas *canvas, const char *title, const char *const *items, unsigned count, unsigned selected) {
    (void)canvas; (void)title; (void)selected;
    if (!command) return -1;
    for (unsigned i = 0; i < count; ++i) {
        if (!strcmp(items[i], command)) { command = NULL; return (int)i; }
    }
    assert(0);
    return -1;
}

static void write_file(const char *path, const char *data) {
    FILE *file = fopen(path, "wb");
    assert(file && fputs(data, file) >= 0 && !fclose(file));
}

static void home_menu(void) {
    const char *error;
    assert(launcher_init(&error) && !launcher_enabled() && !launcher_retained());
    assert(launcher_set_enabled(true, &error) && launcher_enabled() && launcher_retained());
    bool enabled = false;
    assert(settings_flag("quick_launch_menu", &enabled, false, &error) && enabled);
    mask = 0xd3;
    struct s_ns_event key = {.type = 8}, wake = {0};
    action(NULL, 0, 0);
    assert(!refresh(running));
    action(NULL, 0, 0x14c0b);
    action(NULL, 0, 0x14c0d);
    dispatch(running, &key);
    assert(!launches && refresh(running));
    dispatch(running, &wake);
    dispatch(running, &wake);
    assert(launches == 1 && !refresh(running) && mask == 0xd3);
    write_file("ndless/nkits/nconfig.cfg.nconfig.tmp", "recovery");
    assert(!launcher_set_enabled(false, &error) && error && launcher_enabled());
    assert(!unlink("ndless/nkits/nconfig.cfg.nconfig.tmp"));
    action(NULL, 0, 0x14c0d);
    assert(refresh(running) && launcher_set_enabled(false, &error));
    dispatch(running, &wake);
    assert(launches == 1 && !launcher_enabled());
    assert(settings_flag("quick_launch_menu", &enabled, false, &error) && !enabled);
}

#define KEY(key) { KEY_NSPIRE_##key.id, 20 }
#define GAP {0, 20}
#define RUN(apps, ...) do { \
    const TestKey keys[] = {__VA_ARGS__}; \
    set_keys(keys, sizeof(keys) / sizeof(*keys)); \
    quick_menu(apps, &launch); \
    assert(key_index == key_count && !command && !pick); \
} while (0)

static void programs(void) {
    QuickLaunch launch;
    const char *error;
    RUN(true, KEY(1));
    assert(!strcmp(launch.program, "nedit.tns") && !*launch.path);
    char editor[FILENAME_MAX], program[FILENAME_MAX];
    snprintf(editor, sizeof(editor), "%s/Apps/nedit.tns", root);
    snprintf(program, sizeof(program), "%s/Apps/音乐 #1=新.tns", root);
    write_file(editor, "Zehn");
    write_file(program, "Zehn");
    assert(quick_pin(editor, true, &error) && quick_pin(editor, true, &error));
    assert(!quick_pin(editor, false, &error) && error);
    RUN(true, KEY(1));
    assert(!strcmp(launch.program, editor));
    pick = program;
    RUN(true, KEY(UP), KEY(ENTER), KEY(ENTER));
    assert(!strcmp(launch.program, program));
    command = "Move up";
    RUN(true, KEY(MENU), KEY(ESC));
    assert(!*launch.program && !*launch.path && strstr(selected_row, "音乐"));
    RUN(true, KEY(5));
    assert(!strcmp(launch.program, program));
    command = "Move down";
    RUN(true, KEY(MENU), KEY(ESC));
    command = "Remove from list";
    RUN(true, KEY(MENU), KEY(ESC));
    assert(!access(program, F_OK));
    RUN(true, KEY(5));
    assert(strcmp(launch.program, program));
    RUN(true, KEY(DOWN), KEY(ENTER), KEY(ESC), KEY(ESC));
    assert(!*launch.path && !*launch.program && !strcmp(selected_row, "Recent and pinned"));
}

static void folders(void) {
    QuickLaunch launch;
    char dir[FILENAME_MAX], file[FILENAME_MAX];
    snprintf(dir, sizeof(dir), "%s/Apps", root);
    snprintf(file, sizeof(file), "%s/Apps/nedit.tns", root);
    const TestKey add[] = {KEY(ENTER), KEY(ESC)};
    set_keys(add, sizeof(add) / sizeof(*add));
    quick_folders(dir, &launch);
    assert(!launch.path[0] && strstr(selected_row, "Apps"));
    const TestKey open[] = {KEY(ENTER)};
    set_keys(open, 1);
    pick = file;
    quick_folders(root, &launch);
    assert(!pick && !strcmp(launch.path, file) && !*launch.program);
    const TestKey remove[] = {KEY(MENU), KEY(ESC)};
    set_keys(remove, sizeof(remove) / sizeof(*remove));
    command = "Remove from list";
    quick_folders(root, &launch);
    assert(!command && !access(file, F_OK) && !strcmp(selected_row, "Add selected folder"));
}

static void recent(void) {
    QuickLaunch launch;
    const char *error;
    char one[FILENAME_MAX], two[FILENAME_MAX], path[FILENAME_MAX];
    snprintf(one, sizeof(one), "%s/Apps/文件 #1=a.cfg", root);
    snprintf(two, sizeof(two), "%s/Apps/notes", root);
    write_file(one, "notes");
    write_file(two, "");
    assert(!quick_pin(two, true, &error) && error);
    assert(!quick_pin("/private/hidden.txt", false, &error) && error);
    snprintf(path, sizeof(path), "%s/Apps/../Apps/notes", root);
    assert(!quick_pin(path, false, &error) && error);
    quick_record(one);
    quick_record(two);
    quick_record(one);
    RUN(true, KEY(ENTER), KEY(ENTER));
    assert(!*launch.program && !strcmp(launch.path, one));
    command = "Pin";
    RUN(false, KEY(MENU), KEY(ESC));
    assert(!*launch.program && !*launch.path && strstr(selected_row, "* 文件"));
    for (int i = 0; i < 12; ++i) {
        snprintf(path, sizeof(path), "%s/Apps/item%d", root, i);
        write_file(path, "");
        quick_record(path);
    }
    quick_record(one);
    RUN(false, KEY(DOWN), KEY(ENTER));
    assert(!strcmp(launch.path, path));
    RUN(false, KEY(UP), GAP, KEY(UP), GAP, KEY(UP), GAP, KEY(UP), KEY(ENTER));
    assert(strstr(launch.path, "/item2"));
    confirm = 2;
    RUN(false, KEY(DOWN), GAP, KEY(DOWN), KEY(ENTER), KEY(UP), GAP, KEY(UP), KEY(ENTER));
    assert(strstr(launch.path, "/item2"));
    confirm = 1;
    RUN(false, KEY(DOWN), GAP, KEY(DOWN), KEY(ENTER), KEY(DOWN), KEY(ENTER));
    assert(!strcmp(launch.path, one));
    command = "Unpin";
    RUN(false, KEY(MENU), KEY(ESC));
    assert(!strcmp(selected_row, "文件 #1=a.cfg"));
    command = "Remove from list";
    RUN(false, KEY(MENU), KEY(ESC));
    assert(!strcmp(selected_row, "Pin a file...") && !access(one, F_OK));
    pick = two;
    RUN(false, KEY(ENTER), KEY(ENTER));
    assert(!strcmp(launch.path, two));
    assert(!unlink(two));
    RUN(false, KEY(ENTER), KEY(ESC));
    assert(!*launch.path && !*launch.program && errors == 1);
    write_file("ndless/nkits/nconfig-recent.cfg", "+/private/hidden.txt\n/hidden\n");
    language = UI_CHINESE;
    RUN(false, KEY(ESC));
    assert(!strcmp(selected_row, "固定文件…"));
    language = UI_FRENCH;
    RUN(false, KEY(ESC));
    assert(!strcmp(selected_row, "Épingler un fichier…"));
}

int main(void) {
    char cwd[FILENAME_MAX], error[FILENAME_MAX + 160];
    assert(getcwd(cwd, sizeof(cwd)) && mkdtemp(root) && !chdir(root));
    assert(!mkdir("Apps", 0700));
    home_menu();
    programs();
    folders();
    recent();
    assert(!chdir(cwd) && files_delete(root, error, sizeof(error)));
    puts("nConfig quick launch tests passed");
    return 0;
}
