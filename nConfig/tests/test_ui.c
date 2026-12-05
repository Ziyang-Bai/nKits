#include "../src/ui.c"

#include <assert.h>
#include <unistd.h>

static char documents[] = "/tmp/nconfig-ui-XXXXXX";
static UiLanguage language;
static bool pinyin;
static PinyinOptions pinyin_options, form_options;
static bool form_saved, unavailable;
static unsigned option_saves;
static unsigned messages, forms, refreshed;
static const int *keys;
static unsigned key_count, key_index;
static bool pressed;
static char highlight[128], frames[32][128];
static unsigned frame_count;

static struct {
    const char *heading;
    unsigned selected;
    int choice;
} steps[16];
static unsigned step_count, step_index;

const UiTheme ui_themes[3] = {{0}};
const char *get_documents_dir(void) { return documents; }
UiLanguage ui_language(void) { return language; }
const char *ui_text(const char *en, const char *zh, const char *fr) {
    return language == UI_CHINESE ? zh : language == UI_FRENCH ? fr : en;
}
bool ime_enabled(void) { return pinyin; }
const char *ime_issue(void) { return unavailable ? "Module unavailable" : NULL; }
bool ime_set_enabled(bool value, const char **error) { pinyin = value; *error = NULL; return true; }
const PinyinOptions *ime_options(void) { return &pinyin_options; }
bool ime_set_options(PinyinOptions value, const char **error) {
    pinyin_options = value; ++option_saves; *error = NULL; return true;
}

bool ui_canvas_open(UiCanvas *canvas) { memset(canvas, 0, sizeof(*canvas)); return true; }
void ui_canvas_close(UiCanvas *canvas) { (void)canvas; }
void ui_canvas_begin(UiCanvas *canvas) { (void)canvas; highlight[0] = 0; }
void ui_canvas_end(UiCanvas *canvas) { (void)canvas; }
uint16_t *ui_canvas_pixels(const UiCanvas *canvas) { (void)canvas; return NULL; }
void ui_draw_header(Gc gc, const UiTheme *theme, const char *heading) {
    (void)gc; (void)theme; (void)heading;
}
void ui_draw_footer(Gc gc, const UiTheme *theme, const char *body) {
    (void)gc; (void)theme; (void)body;
}
void ui_draw_row_text(Gc gc, const char *text, int x, int y, int width, gui_gc_Font font, int color) {
    (void)gc; (void)text; (void)x; (void)y; (void)width; (void)font; (void)color;
}
void ui_draw_row(Gc gc, const UiTheme *theme, int y, const char *text, bool selected) {
    (void)gc; (void)theme; (void)y;
    if (selected) { assert(strlen(text) < sizeof(highlight)); strcpy(highlight, text); }
}
void ui_draw_file_row(Gc gc, const UiTheme *theme, int y, const char *name, bool directory, bool selected) {
    (void)directory;
    ui_draw_row(gc, theme, y, name, selected);
}
void lcd_blit(void *pixels, int mode) {
    (void)pixels; (void)mode;
    assert(frame_count < sizeof(frames) / sizeof(*frames));
    strcpy(frames[frame_count++], highlight);
}
bool test_key_pressed(t_key key) {
    assert(key_index < key_count);
    if (key.id != keys[key_index]) return false;
    pressed = true;
    return true;
}
void wait_no_key_pressed(void) {
    if (pressed) { ++key_index; pressed = false; }
}
void msleep(unsigned milliseconds) { (void)milliseconds; assert(!"unexpected input wait"); }
void refresh_docbrowser(int event) { assert(event == 0x1B5A); ++refreshed; }
void ui_message(const char *heading, const char *body) { (void)heading; (void)body; ++messages; }
int ui_confirm(const char *heading, const char *body, const char *first, const char *second) {
    (void)heading; (void)body; (void)first; (void)second;
    assert(!"unexpected confirmation");
    return 0;
}
void ui_about(const char *program, const char *credits, const char *license) {
    (void)program; (void)credits; (void)license;
    assert(!"unexpected about page");
}
bool ui_form(const char *heading, UiField *fields, unsigned count) {
    if (!strcmp(heading, L("Pinyin settings", "拼音设置"))) {
        assert(count == 1 + PINYIN_FUZZY_COUNT);
        assert(!strcmp(fields[0].label, L("Abbreviated Pinyin", "简拼")));
        assert(fields[0].type == UI_FIELD_CHECK && *fields[0].value == pinyin_options.abbreviation);
        *fields[0].value = form_options.abbreviation;
        for (unsigned i = 0; i < PINYIN_FUZZY_COUNT; ++i) {
            const PinyinFuzzyPair *pair = &pinyin_fuzzy_pairs[i];
            char label[32];
            snprintf(label, sizeof(label), "%s %s / %s", L("Fuzzy", "模糊音"), pair->first, pair->second);
            assert(!strcmp(fields[i + 1].label, label) && fields[i + 1].type == UI_FIELD_CHECK);
            assert(*fields[i + 1].value == ((pinyin_options.fuzzy & pair->flag) != 0));
            *fields[i + 1].value = (form_options.fuzzy & pair->flag) != 0;
        }
        ++forms;
        return form_saved;
    }
    assert(!strcmp(heading, L("File association", "文件关联")) && count == 3);
    assert(!strcmp(fields[1].label, L("Extension", "扩展名")));
    assert(!strcmp(fields[2].label, L("Program basename", "程序基本名")));
    ++forms;
    return false;
}
int ui_menu(UiCanvas *canvas, const char *heading, const char *const *items, unsigned count, unsigned selected) {
    (void)canvas;
    assert(step_index < step_count);
    assert(!strcmp(heading, steps[step_index].heading));
    assert(selected == steps[step_index].selected);
    if (!strcmp(heading, L("System Pinyin", "系统拼音"))) {
        assert(count == 4 && !strcmp(items[2], L("Pinyin settings", "拼音设置")));
        assert(!strcmp(items[3], L("Back", "返回")));
    }
    return steps[step_index++].choice;
}

static void step(const char *heading, unsigned selected, int choice) {
    assert(step_count < sizeof(steps) / sizeof(*steps));
    steps[step_count].heading = heading;
    steps[step_count].selected = selected;
    steps[step_count++].choice = choice;
}
static void reset(const int *script, unsigned count) {
    step_count = step_index = key_index = frame_count = messages = 0;
    keys = script; key_count = count; pressed = false;
}
static void join(char *path, const char *name) {
    assert(browser_join_path(path, FILENAME_MAX, documents, name));
}
static void make_file(const char *name, const char *text) {
    char path[FILENAME_MAX];
    join(path, name);
    FILE *file = fopen(path, "wb");
    assert(file && fputs(text, file) >= 0 && fclose(file) == 0);
}

static void test_menus(void) {
    const int script[] = {KEY_NSPIRE_ESC.id};
    char self[FILENAME_MAX];
    reset(script, sizeof(script) / sizeof(*script));
    pinyin = false;
    step(title, 0, 3);
    step(L("System Pinyin", "系统拼音"), 0, 1);
    step(L("System Pinyin", "系统拼音"), 1, -1);
    step(title, 3, 2);
    step(L("Startup", "启动项"), 0, 1);
    step(L("Startup", "启动项"), 1, -1);
    step(title, 2, -1);
    join(self, "nconfig.tns");
    assert(nconfig_run(self) == 0 && pinyin);
    assert(step_index == step_count && key_index == key_count);
    assert(messages == 0);
}

static void test_pinyin_settings(App *app) {
    pinyin_options = (PinyinOptions){true, PINYIN_FUZZY_Z_ZH};
    form_options = (PinyinOptions){false, PINYIN_FUZZY_AN_ANG | PINYIN_FUZZY_IN_ING};
    form_saved = false;
    unsigned saves = option_saves;
    reset(NULL, 0);
    step(L("System Pinyin", "系统拼音"), 0, 2);
    step(L("System Pinyin", "系统拼音"), 2, -1);
    ime_page(app);
    assert(step_index == step_count && option_saves == saves && messages == 0);
    assert(pinyin_options.abbreviation && pinyin_options.fuzzy == PINYIN_FUZZY_Z_ZH);
    form_saved = true;
    unavailable = true;
    reset(NULL, 0);
    step(L("System Pinyin", "系统拼音"), 0, 2);
    step(L("System Pinyin", "系统拼音"), 2, 3);
    ime_page(app);
    assert(step_index == step_count && option_saves == saves + 1 && messages == 0);
    assert(pinyin_options.abbreviation == form_options.abbreviation && pinyin_options.fuzzy == form_options.fuzzy);
    unavailable = false;
}

static void test_configuration(App *app) {
    reset(NULL, 0);
    step(L("File associations", "文件关联"), 0, 1);
    step("ext.txt", 0, -1);
    step(L("File associations", "文件关联"), 1, -1);
    config_page(app, true);
    assert(step_index == step_count && messages == 2);
    reset(NULL, 0);
    step(L("Associated program", "关联程序"), 0, 1);
    unsigned before = forms;
    edit_config(app, NULL, true);
    assert(forms == before + 1 && step_index == step_count);
}

static void test_browse(App *app) {
    const int script[] = {
        KEY_NSPIRE_DOWN.id, KEY_NSPIRE_ENTER.id,
        KEY_NSPIRE_DOWN.id, KEY_NSPIRE_ENTER.id,
        KEY_NSPIRE_ESC.id, KEY_NSPIRE_ESC.id, KEY_NSPIRE_ESC.id
    };
    char output[FILENAME_MAX];
    reset(script, sizeof(script) / sizeof(*script));
    assert(!browse(app, PICK_FILE, output));
    assert(key_index == key_count && frame_count == 7);
    assert(!strcmp(frames[5], "gamma") && !strcmp(frames[6], "beta"));
}

static void cleanup(void) {
    char error[FILENAME_MAX + 160];
    assert(files_delete(documents, error, sizeof(error)));
}

int main(void) {
    App app = {0};
    char path[FILENAME_MAX], self[FILENAME_MAX];
    assert(mkdtemp(documents) && atexit(cleanup) == 0);
    join(path, "beta/gamma");
    char error[FILENAME_MAX + 160];
    assert(files_mkdirs(path, error, sizeof(error)));
    join(path, "beta/alpha");
    assert(mkdir(path, 0700) == 0);
    join(path, "alpha");
    assert(mkdir(path, 0700) == 0);
    make_file("beta/gamma/inside.txt", "inside");
    make_file("ndless.cfg.tns", "ext.txt=nedit\n");
    join(self, "nconfig.tns");
    assert(startup_init(&app.startup, documents, self));
    join(path, "ndless.cfg.tns");
    assert(config_load(&app.config, path));
    app.loaded = true;
    for (language = UI_ENGLISH; language <= UI_CHINESE; ++language) {
        test_menus();
        test_pinyin_settings(&app);
        test_configuration(&app);
        test_browse(&app);
    }
    assert(!refreshed);
    config_free(&app.config);
    puts("nConfig UI navigation tests passed");
    return 0;
}
