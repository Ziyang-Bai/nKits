#include "../src/ui.c"
#include "../../common/tests/canvas/keys.h"

#include <assert.h>
#include <unistd.h>

static char documents[] = "/tmp/nconfig-ui-XXXXXX";
static UiLanguage language;
static bool pinyin, skip_save, shutdown_menu, show_files, launcher;
static const char *documents_error, *launcher_error;
static unsigned save_calls, information_calls, phrase_calls;
static bool information_about;
static int answers[4];
static unsigned answer_count, answer_index;
static char last_message[FILENAME_MAX + 256];
static PinyinOptions pinyin_options, form_options;
static bool form_saved, unavailable;
static unsigned option_saves;
static unsigned messages, forms, refreshed;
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
bool save_enabled(void) { return skip_save; }
const char *save_issue(void) { return NULL; }
bool save_set_enabled(bool value, const char **error) {
    skip_save = value; ++save_calls; *error = NULL; return true;
}
bool power_enabled(void) { return shutdown_menu; }
const char *power_issue(void) { return NULL; }
bool power_set_enabled(bool value, const char **error) {
    shutdown_menu = value; *error = NULL; return true;
}
bool documents_enabled(void) { return show_files; }
bool documents_set_enabled(bool value, const char **error) {
    *error = documents_error;
    if (*error) return false;
    show_files = value;
    return true;
}
bool launcher_enabled(void) { return launcher; }
bool launcher_set_enabled(bool value, const char **error) {
    *error = launcher_error;
    if (*error) return false;
    launcher = value;
    return true;
}
void phrases_menu(void) { ++phrase_calls; }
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
void refresh_docbrowser(int event) { assert(event == 0x1B5A); ++refreshed; }
void ui_message(const char *heading, const char *body) {
    (void)heading; snprintf(last_message, sizeof(last_message), "%s", body); ++messages;
}
int ui_confirm(const char *heading, const char *body, const char *first, const char *second) {
    assert(!strcmp(heading, title) && strstr(body, "Ctrl+W"));
    assert(!strcmp(first, L("Discard without asking", "不询问并丢弃", "Abandonner sans demander")));
    assert(!strcmp(second, L("Cancel", "取消", "Annuler")));
    assert(answer_index < answer_count);
    return answers[answer_index++];
}
void ui_information(const char *program, const char *description,
                    const char *const lines[][3], unsigned count,
                    const char *license, bool about) {
    assert(!strcmp(program, title) && description[0] && !strcmp(license, "GPL-3.0-or-later"));
    assert(lines == help && count == sizeof(help) / sizeof(*help));
    for (unsigned i = 0; i < count; ++i) {
        const char *row = lines[i][language];
        const char *tab = strchr(row, '\t');
        assert(tab && tab != row && tab[1]);
    }
    ++information_calls; information_about = about;
}
bool ui_form(const char *heading, UiField *fields, unsigned count) {
    if (!strcmp(heading, L("Pinyin settings", "拼音设置", "Réglages Pinyin"))) {
        assert(count == 1 + PINYIN_FUZZY_COUNT);
        assert(!strcmp(fields[0].label, L("Abbreviated Pinyin", "简拼", "Pinyin abrégé")));
        assert(fields[0].type == UI_FIELD_CHECK && *fields[0].value == pinyin_options.abbreviation);
        *fields[0].value = form_options.abbreviation;
        for (unsigned i = 0; i < PINYIN_FUZZY_COUNT; ++i) {
            const PinyinFuzzyPair *pair = &pinyin_fuzzy_pairs[i];
            char label[32];
            snprintf(label, sizeof(label), "%s %s / %s", L("Fuzzy", "模糊音", "Approximation"), pair->first, pair->second);
            assert(!strcmp(fields[i + 1].label, label) && fields[i + 1].type == UI_FIELD_CHECK);
            assert(*fields[i + 1].value == ((pinyin_options.fuzzy & pair->flag) != 0));
            *fields[i + 1].value = (form_options.fuzzy & pair->flag) != 0;
        }
        ++forms;
        return form_saved;
    }
    assert(!strcmp(heading, L("File association", "文件关联", "Association de fichiers")) && count == 3);
    assert(!strcmp(fields[1].label, L("Extension", "扩展名", "Extension")));
    assert(!strcmp(fields[2].label, L("Program basename", "程序基本名", "Nom du programme sans extension")));
    ++forms;
    return false;
}
int ui_menu(UiCanvas *canvas, const char *heading, const char *const *items, unsigned count, unsigned selected) {
    (void)canvas;
    assert(step_index < step_count);
    assert(!strcmp(heading, steps[step_index].heading));
    assert(selected == steps[step_index].selected);
    if (!strcmp(heading, title)) {
        assert(count <= UI_VISIBLE_ROWS && !strcmp(items[count - 1], L("Exit", "退出", "Quitter")));
    }
    if (!strcmp(heading, L("System tweaks", "系统微调", "Réglages système"))) {
        assert(count == 4 && !strcmp(items[0], L("Skip save confirmation", "跳过保存确认", "Ignorer la confirmation")));
    }
    if (!strcmp(heading, L("Input methods", "输入法", "Méthodes de saisie"))) {
        assert(count == 2 && !strcmp(items[1], L("Personal phrases", "个人词库", "Expressions personnelles")));
    }
    if (!strcmp(heading, L("System Pinyin", "系统拼音", "Pinyin système"))) {
        assert(count == 4 && !strcmp(items[2], L("Pinyin settings", "拼音设置", "Réglages Pinyin")));
        assert(!strcmp(items[3], L("Back", "返回", "Retour")));
    }
    const bool *enabled = NULL;
    if (!strcmp(heading, L("Power off in Home settings", "首页设置中的“关机”", "Éteindre dans les réglages")))
        enabled = &shutdown_menu;
    if (!strcmp(heading, L("Home quick launcher", "首页快捷启动器", "Lanceur rapide de l’accueil")))
        enabled = &launcher;
    if (!strcmp(heading, L("My Documents enhancements", "我的文档增强", "Outils de Mes classeurs")))
        enabled = &show_files;
    if (enabled) {
        assert(count == 3);
        assert(!strcmp(items[0], *enabled ? L("Status: On", "状态：开启", "État : actif") :
                                          L("Status: Off", "状态：关闭", "État : inactif")));
        assert(!strcmp(items[1], *enabled ? L("Turn off", "关闭", "Désactiver") : L("Turn on", "开启", "Activer")));
    }
    int choice = steps[step_index++].choice;
    assert(choice < (int)count);
    return choice;
}

static void step(const char *heading, unsigned selected, int choice) {
    assert(step_count < sizeof(steps) / sizeof(*steps));
    steps[step_count].heading = heading;
    steps[step_count].selected = selected;
    steps[step_count++].choice = choice;
}
static void reset(const TestKey *script, unsigned count) {
    step_count = step_index = frame_count = messages = 0;
    answer_count = answer_index = 0;
    set_keys(script, count);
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
    const TestKey script[] = {{KEY_NSPIRE_ESC.id, 20}};
    char self[FILENAME_MAX];
    reset(script, sizeof(script) / sizeof(*script));
    pinyin = false;
    unsigned before = phrase_calls;
    const char *input = L("Input methods", "输入法", "Méthodes de saisie");
    step(title, 0, 3);
    step(input, 0, 0);
    step(L("System Pinyin", "系统拼音", "Pinyin système"), 0, 1);
    step(L("System Pinyin", "系统拼音", "Pinyin système"), 1, -1);
    step(input, 0, 1);
    step(input, 1, -1);
    step(title, 3, 1);
    step(L("Startup", "启动项", "Démarrage"), 0, 1);
    step(L("Startup", "启动项", "Démarrage"), 1, -1);
    step(title, 1, 3);
    step(input, 1, -1);
    step(title, 3, -1);
    join(self, "nconfig.tns");
    assert(nconfig_run(self) == 0 && pinyin && phrase_calls == before + 1);
    assert(step_index == step_count && key_index == key_count);
    assert(messages == 0);
}

static void test_ndless_menu(void) {
    char self[FILENAME_MAX], path[FILENAME_MAX];
    join(self, "nconfig.tns");
    join(path, "ndless.cfg.tns");
    const char *heading = L("Ndless configuration", "Ndless 配置", "Configuration Ndless");
    reset(NULL, 0);
    step(title, 0, 0);
    step(heading, 0, 2);
    step(heading, 2, 1);
    step(L("All configuration", "全部配置", "Toute la configuration"), 0, -1);
    step(heading, 1, 0);
    step(L("File associations", "文件关联", "Associations de fichiers"), 0, -1);
    step(heading, 0, -1);
    step(title, 0, -1);
    assert(nconfig_run(self) == 0 && step_index == step_count);
    assert(messages == 2 && !strcmp(last_message, path));
}

static void test_pinyin_settings(App *app) {
    pinyin_options = (PinyinOptions){true, PINYIN_FUZZY_Z_ZH};
    form_options = (PinyinOptions){false, PINYIN_FUZZY_AN_ANG | PINYIN_FUZZY_IN_ING};
    form_saved = false;
    unsigned saves = option_saves;
    reset(NULL, 0);
    step(L("System Pinyin", "系统拼音", "Pinyin système"), 0, 2);
    step(L("System Pinyin", "系统拼音", "Pinyin système"), 2, -1);
    ime_page(app);
    assert(step_index == step_count && option_saves == saves && messages == 0);
    assert(pinyin_options.abbreviation && pinyin_options.fuzzy == PINYIN_FUZZY_Z_ZH);
    form_saved = true;
    unavailable = true;
    reset(NULL, 0);
    step(L("System Pinyin", "系统拼音", "Pinyin système"), 0, 2);
    step(L("System Pinyin", "系统拼音", "Pinyin système"), 2, 3);
    ime_page(app);
    assert(step_index == step_count && option_saves == saves + 1 && messages == 0);
    assert(pinyin_options.abbreviation == form_options.abbreviation && pinyin_options.fuzzy == form_options.fuzzy);
    unavailable = false;
}

static void test_save_warning(App *app) {
    reset(NULL, 0);
    skip_save = false;
    unsigned before = save_calls;
    answers[0] = 0; answers[1] = 1; answer_count = 2;
    const char *heading = L("Skip save confirmation", "跳过保存确认", "Ignorer la confirmation");
    step(heading, 0, 1);
    step(heading, 1, 1);
    step(heading, 1, 1);
    step(heading, 1, 2);
    save_page(app, heading);
    assert(!skip_save && save_calls == before + 2 && answer_index == answer_count);
    assert(step_index == step_count);
}

static void test_power_menu(void) {
    char self[FILENAME_MAX];
    join(self, "nconfig.tns");
    reset(NULL, 0);
    shutdown_menu = false;
    const char *heading = L("Power off in Home settings", "首页设置中的“关机”", "Éteindre dans les réglages");
    const char *tweaks = L("System tweaks", "系统微调", "Réglages système");
    step(title, 0, 2);
    step(tweaks, 0, 1);
    step(heading, 0, 1);
    step(heading, 1, -1);
    step(tweaks, 1, -1);
    step(title, 2, 2);
    step(tweaks, 1, 1);
    step(heading, 0, 1);
    step(heading, 1, 2);
    step(tweaks, 1, -1);
    step(title, 2, 6);
    assert(nconfig_run(self) == 0 && step_index == step_count && !shutdown_menu);
}

static void test_launcher_menu(void) {
    char self[FILENAME_MAX];
    join(self, "nconfig.tns");
    const char *tweaks = L("System tweaks", "系统微调", "Réglages système");
    const char *heading = L("Home quick launcher", "首页快捷启动器", "Lanceur rapide de l’accueil");
    reset(NULL, 0);
    step(title, 0, 2);
    step(tweaks, 0, 2);
    step(heading, 0, 0);
    step(heading, 0, 1);
    step(heading, 1, -1);
    step(tweaks, 2, -1);
    step(title, 2, -1);
    assert(nconfig_run(self) == 0 && step_index == step_count && launcher);
    assert(messages == 1 && strstr(last_message, L("Home > Settings", "首页 > 设置", "Accueil > Réglages")));

    launcher_error = "Cannot write file";
    for (int attempt = 0; attempt < 2; ++attempt) {
        reset(NULL, 0);
        step(title, 0, 2);
        step(tweaks, 0, 2);
        step(heading, 0, 1);
        step(heading, 1, 2);
        step(tweaks, 2, -1);
        step(title, 2, -1);
        assert(nconfig_run(self) == 0 && step_index == step_count);
        if (launcher_error) {
            assert(launcher && messages == 1);
            assert(!strcmp(last_message, L("Cannot write file", "无法写入文件", "Impossible d’écrire le fichier")));
            launcher_error = NULL;
        } else assert(!launcher && !messages);
    }
}

static void test_documents_menu(void) {
    char self[FILENAME_MAX];
    join(self, "nconfig.tns");
    const char *tweaks = L("System tweaks", "系统微调", "Réglages système");
    const char *heading = L("My Documents enhancements", "我的文档增强", "Outils de Mes classeurs");
    reset(NULL, 0);
    step(title, 0, 2);
    step(tweaks, 0, 3);
    step(heading, 0, 0);
    step(heading, 0, 1);
    step(heading, 1, -1);
    step(tweaks, 3, -1);
    step(title, 2, 6);
    assert(nconfig_run(self) == 0 && step_index == step_count && show_files);
    assert(messages == 1 && strstr(last_message, L("My Documents", "我的文档", "Mes classeurs")));

    reset(NULL, 0);
    documents_error = "Native file browser changed; restart calculator";
    step(title, 0, 2);
    step(tweaks, 0, 3);
    step(heading, 0, 1);
    step(heading, 1, 2);
    step(tweaks, 3, -1);
    step(title, 2, -1);
    assert(nconfig_run(self) == 0 && step_index == step_count && show_files);
    assert(messages == 1 && strstr(last_message, L("restart", "重启", "redémarrez")));

    reset(NULL, 0);
    documents_error = NULL;
    step(title, 0, 2);
    step(tweaks, 0, 3);
    step(heading, 0, 1);
    step(heading, 1, 2);
    step(tweaks, 3, -1);
    step(title, 2, -1);
    assert(nconfig_run(self) == 0 && step_index == step_count && !show_files && !messages);
}

static void test_information(void) {
    char self[FILENAME_MAX];
    join(self, "nconfig.tns");
    reset(NULL, 0);
    unsigned before = information_calls;
    step(title, 0, 4);
    step(title, 4, 5);
    step(title, 5, 6);
    assert(nconfig_run(self) == 0 && step_index == step_count);
    assert(information_calls == before + 2 && information_about);
}

static void test_error_language(void) {
    reset(NULL, 0);
    nconfig_error("Cannot read file: /documents/example.tns");
    assert(!strcmp(last_message,
        L("Cannot read file: /documents/example.tns", "无法读取文件: /documents/example.tns",
          "Impossible de lire le fichier: /documents/example.tns")));
}

static void test_configuration(App *app) {
    reset(NULL, 0);
    step(L("File associations", "文件关联", "Associations de fichiers"), 0, 1);
    step("ext.txt", 0, -1);
    step(L("File associations", "文件关联", "Associations de fichiers"), 1, -1);
    config_page(app, true);
    assert(step_index == step_count && messages == 2);
    reset(NULL, 0);
    step(L("Associated program", "关联程序", "Programme associé"), 0, 1);
    unsigned before = forms;
    edit_config(app, NULL, true);
    assert(forms == before + 1 && step_index == step_count);
}

static void test_browse(App *app) {
    const TestKey script[] = {
        {KEY_NSPIRE_DOWN.id, 20}, {KEY_NSPIRE_ENTER.id, 600},
        {KEY_NSPIRE_DOWN.id, 20}, {KEY_NSPIRE_ENTER.id, 600},
        {KEY_NSPIRE_ESC.id, 600}, {KEY_NSPIRE_ESC.id, 600}, {KEY_NSPIRE_ESC.id, 20}
    };
    char output[FILENAME_MAX];
    reset(script, sizeof(script) / sizeof(*script));
    assert(!browse(&app->canvas, &app->startup, PICK_FILE, output));
    assert(key_index == key_count && frame_count == 7);
    assert(!strcmp(frames[5], "gamma") && !strcmp(frames[6], "beta"));

    const TestKey held[] = {{KEY_NSPIRE_DOWN.id, 420}, {KEY_NSPIRE_ENTER.id, 600}};
    reset(held, sizeof(held) / sizeof(*held));
    assert(browse(&app->canvas, &app->startup, PICK_FILE, output));
    assert(key_index == key_count && frame_count == 3);
    assert(!strcmp(output, app->config.path));

    const TestKey pick[] = {
        {KEY_NSPIRE_DOWN.id, 20}, {KEY_NSPIRE_ENTER.id, 20},
        {KEY_NSPIRE_DOWN.id, 20}, {KEY_NSPIRE_ENTER.id, 20}, {KEY_NSPIRE_ENTER.id, 20}
    };
    reset(pick, sizeof(pick) / sizeof(*pick));
    assert(nconfig_pick_file(output));
    char expected[FILENAME_MAX];
    join(expected, "beta/gamma/inside.txt");
    assert(!strcmp(output, expected));
    reset(script, sizeof(script) / sizeof(*script));
    assert(!nconfig_pick_file(output) && !strcmp(output, expected));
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
    for (language = UI_ENGLISH; language <= UI_FRENCH; ++language) {
        test_menus();
        test_ndless_menu();
        test_save_warning(&app);
        test_power_menu();
        test_launcher_menu();
        test_documents_menu();
        test_information();
        test_error_language();
        test_pinyin_settings(&app);
        test_configuration(&app);
        test_browse(&app);
    }
    assert(!refreshed);
    config_free(&app.config);
    puts("nConfig UI navigation tests passed");
    return 0;
}
