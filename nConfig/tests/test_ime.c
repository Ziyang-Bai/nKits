#include "ime.h"
#include "config.h"
#include "files.h"
#include "nEdit/pinyin/loader.h"
#include "nEdit/pinyin/system.h"
#include "nEdit/src/ime.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        exit(1); \
    } \
} while (0)

static char root[] = "/tmp/nconfig-ime-XXXXXX";
static char cwd[FILENAME_MAX], app[FILENAME_MAX], shared[FILENAME_MAX], sibling[FILENAME_MAX];
static char preferences[FILENAME_MAX];
static char loaded[FILENAME_MAX];
static struct { bool installed, enabled, foreground; PinyinOptions options; } module;
static unsigned calls[PINYIN_SYSTEM_READ + 1];
static PinyinPhrases live;
static PinyinLearning learned;
static PinyinClipboard history;
static char native_clip[PINYIN_CLIPBOARD_BYTES + 1];
static const char *external_edit;
static int rejected = -1, editor_result = 1;
static ImeHost *editor_host;

const char *get_documents_dir(void) {
    return root;
}

UiLanguage ui_language(void) {
    return UI_FRENCH;
}

static void setting(const char *value);

int nl_exec(const char *path, int argc, char *argv[]) {
    CHECK(argc == 1 && argv && argv[0]);
    CHECK(strlen(path) < sizeof(loaded));
    strcpy(loaded, path);
    uintptr_t address;
    if (sscanf(argv[0], "--nedit-ime=%" SCNxPTR, &address) == 1) {
        CHECK((ImeHost *)address == editor_host);
        return editor_result;
    }
    CHECK(sscanf(argv[0], "--nkits-system-ime=%" SCNxPTR, &address) == 1);
    PinyinSystemRequest *call = (PinyinSystemRequest *)address;
    CHECK(call->abi == PINYIN_SYSTEM_ABI && call->size == sizeof(*call));
    CHECK(call->action <= PINYIN_SYSTEM_READ);
    ++calls[call->action];
    if (rejected == (int)call->action) {
        if (external_edit) setting(external_edit);
        strcpy(call->error, "Module control rejected");
        return -1;
    }
    switch (call->action) {
        case PINYIN_SYSTEM_ENABLE:
            CHECK(call->language == UI_FRENCH);
            module.installed = module.enabled = module.foreground = true;
            module.options = call->options;
            break;
        case PINYIN_SYSTEM_DISABLE: module.enabled = false; break;
        case PINYIN_SYSTEM_SUSPEND:
            if (module.installed) module.foreground = true;
            break;
        case PINYIN_SYSTEM_RESUME:
            if (module.installed) module.foreground = false;
            break;
        case PINYIN_SYSTEM_QUERY: break;
        case PINYIN_SYSTEM_CONFIGURE:
            if (module.enabled && module.options.clipboard != call->options.clipboard) {
                if (module.options.clipboard && history.count && !strcmp(native_clip, history.text[0]))
                    native_clip[0] = 0;
                history.count = 0;
            }
            if (module.installed) module.options = call->options;
            break;
        case PINYIN_SYSTEM_PHRASES:
            CHECK(module.enabled && pinyin_phrases_load(&live, root));
            pinyin_learning_load(&learned, root, true);
            break;
        case PINYIN_SYSTEM_DELETE:
        case PINYIN_SYSTEM_CLEAR:
            history.count = 0;
            break;
        case PINYIN_SYSTEM_SEND:
            if (!module.enabled || call->length > PINYIN_CLIPBOARD_BYTES) return -1;
            if (module.options.clipboard) {
                if (history.count < PINYIN_CLIPBOARD_ITEMS) ++history.count;
                memmove(history.text + 1, history.text, (history.count - 1) * sizeof(history.text[0]));
            } else history.count = 1;
            memcpy(history.text[0], call->clipboard, call->length);
            history.text[0][call->length] = 0;
            if (module.options.clipboard) strcpy(native_clip, history.text[0]);
            break;
        case PINYIN_SYSTEM_READ:
            if (!module.enabled) return -1;
            if (call->history) {
                if (!module.options.clipboard) return -1;
                *call->history = history;
                break;
            }
            if (!history.count || call->length <= strlen(history.text[0])) return -1;
            strcpy(call->clipboard, history.text[0]);
            call->length = strlen(history.text[0]);
            break;
    }
    call->installed = module.installed;
    call->enabled = module.enabled;
    if (module.installed) call->options = module.options;
    return 0;
}

static void join(char *path, const char *directory, const char *name) {
    CHECK(snprintf(path, FILENAME_MAX, "%s/%s", directory, name) < FILENAME_MAX);
}

static void write_text(const char *path, const char *text) {
    FILE *file = fopen(path, "wb");
    CHECK(file != NULL);
    CHECK(fwrite(text, 1, strlen(text), file) == strlen(text));
    CHECK(fclose(file) == 0);
}

static void setting(const char *value) {
    char path[FILENAME_MAX];
    join(path, preferences, "nconfig.cfg");
    write_text(path, value);
}

static void expect_setting(const char *expected) {
    char path[FILENAME_MAX];
    const char *value;
    size_t length;
    Config cfg = {0};
    join(path, preferences, "nconfig.cfg");
    CHECK(config_load(&cfg, path));
    CHECK(config_get(&cfg, "system_pinyin", &value, &length));
    CHECK(length == strlen(expected) && !memcmp(value, expected, length));
    CHECK(config_get(&cfg, "vendor.flag", &value, &length));
    CHECK(length == 4 && !memcmp(value, "keep", length));
    config_free(&cfg);
}

static void expect_options(PinyinOptions expected) {
    const PinyinOptions *value = ime_options();
    CHECK(value->abbreviation == expected.abbreviation && value->fuzzy == expected.fuzzy);
    CHECK(value->punctuation == expected.punctuation);
    CHECK(value->prediction == expected.prediction && value->typography == expected.typography);
    CHECK(value->clipboard == expected.clipboard);
}

static void expect_saved_options(PinyinOptions expected) {
    char path[FILENAME_MAX];
    const char *value;
    size_t length;
    Config cfg = {0};
    join(path, preferences, "nconfig.cfg");
    CHECK(config_load(&cfg, path));
    CHECK(config_get(&cfg, PINYIN_ABBREVIATION_KEY, &value, &length));
    CHECK(length == 1 && value[0] == (expected.abbreviation ? '1' : '0'));
    CHECK(config_get(&cfg, PINYIN_PUNCTUATION_KEY, &value, &length));
    CHECK(length == 1 && value[0] == (expected.punctuation ? '1' : '0'));
    CHECK(config_get(&cfg, PINYIN_PREDICTION_KEY, &value, &length));
    CHECK(length == 1 && value[0] == (expected.prediction ? '1' : '0'));
    CHECK(config_get(&cfg, PINYIN_TYPOGRAPHY_KEY, &value, &length));
    CHECK(length == 1 && value[0] == (expected.typography ? '1' : '0'));
    CHECK(config_get(&cfg, PINYIN_CLIPBOARD_KEY, &value, &length));
    CHECK(length == 1 && value[0] == (expected.clipboard ? '1' : '0'));
    for (unsigned i = 0; i < PINYIN_FUZZY_COUNT; ++i) {
        CHECK(config_get(&cfg, pinyin_fuzzy_pairs[i].key, &value, &length));
        CHECK(length == 1 && value[0] == (expected.fuzzy & pinyin_fuzzy_pairs[i].flag ? '1' : '0'));
    }
    config_free(&cfg);
}

static void cleanup(void) {
    char error[FILENAME_MAX + 160];
    if (chdir(cwd)) perror("restore cwd");
    if (!files_delete(root, error, sizeof(error))) fprintf(stderr, "cleanup: %s\n", error);
}

static void test_migration(void) {
    char legacy[FILENAME_MAX];
    const char *error;
    join(legacy, root, "nconfig.cfg");
    write_text(legacy, "system_pinyin=0\nvendor.flag=keep\n");
    CHECK(ime_init(&error));
    expect_options((PinyinOptions){0});
    CHECK(access(legacy, F_OK) != 0);
    expect_setting("0");
    write_text(legacy, "system_pinyin=1\nvendor.flag=keep\n");
    CHECK(ime_init(&error) && !ime_enabled());
    expect_setting("0");
    CHECK(access(legacy, F_OK) == 0 && unlink(legacy) == 0);
}

static void test_missing(void) {
    const char *error;
    CHECK(ime_init(&error));
    CHECK(!ime_enabled() && ime_issue());
    CHECK(!ime_available(app));
    CHECK(!ime_set_enabled(true, &error) && strstr(error, "nedit-pinyin.tns"));
    CHECK(!module.installed);
    PinyinOptions value = {.abbreviation = true, .fuzzy = PINYIN_FUZZY_Z_ZH | PINYIN_FUZZY_IN_ING,
        .punctuation = true, .prediction = true};
    unsigned configures = calls[PINYIN_SYSTEM_CONFIGURE];
    CHECK(ime_set_options(value, &error) && !module.installed);
    CHECK(calls[PINYIN_SYSTEM_CONFIGURE] == configures);
    expect_setting("0");
    expect_saved_options(value);
    CHECK(ime_init(&error) && !ime_enabled());
    expect_options(value);
    char temporary[FILENAME_MAX];
    join(temporary, preferences, "nconfig.cfg.nconfig.tmp");
    write_text(temporary, "previous recovery file");
    CHECK(!ime_set_options((PinyinOptions){0}, &error) && strstr(error, "not saved"));
    expect_options(value);
    CHECK(unlink(temporary) == 0);
    setting("system_pinyin=1\nvendor.flag=keep\n");
    CHECK(!ime_init(&error) && strstr(error, "nedit-pinyin.tns"));
    expect_setting("1");
    CHECK(ime_set_options(value, &error) && !module.installed);
    expect_setting("1");
    expect_saved_options(value);
    setting("system_pinyin=0\nvendor.flag=keep\n");
}

static void test_enable(void) {
    const char *error;
    write_text(shared, "shared module fixture");
    CHECK(ime_init(&error));
    CHECK(!ime_enabled() && !ime_issue() && !module.installed);
    CHECK(ime_set_enabled(true, &error));
    CHECK(ime_enabled() && module.enabled && module.foreground);
    CHECK(!strcmp(loaded, shared));
    expect_setting("1");
    ime_foreground(false);
    CHECK(!module.foreground);
    ime_foreground(true);
    CHECK(module.foreground);
}

static void test_options(void) {
    const char *error;
    PinyinOptions value = {.abbreviation = true, .punctuation = true, .prediction = true,
        .typography = true, .clipboard = true};
    for (unsigned i = 0; i < PINYIN_FUZZY_COUNT; ++i) value.fuzzy |= pinyin_fuzzy_pairs[i].flag;
    setting("# note\r\nsystem_pinyin=1 # switch\r\nvendor.flag=keep\r\n"
        "skip_save_confirmation=1 # native documents\r\n"
        "pinyin_abbreviation=0 # abbreviation\r\npinyin_fuzzy_z_zh=0\r\n");
    CHECK(ime_set_options(value, &error));
    expect_options(value);
    expect_saved_options(value);
    CHECK(module.options.abbreviation && module.options.fuzzy == value.fuzzy);
    char path[FILENAME_MAX], text[2048];
    join(path, preferences, "nconfig.cfg");
    FILE *file = fopen(path, "rb");
    CHECK(file != NULL);
    size_t length = fread(text, 1, sizeof(text) - 1, file);
    CHECK(!ferror(file) && fclose(file) == 0);
    text[length] = 0;
    CHECK(strstr(text, "# note\r\nsystem_pinyin=1 # switch\r\nvendor.flag=keep\r\n"));
    CHECK(strstr(text, "pinyin_abbreviation=1 # abbreviation\r\n"));
    module.installed = module.enabled = false;
    CHECK(ime_init(&error) && ime_enabled());
    expect_options(value);
    CHECK(module.options.abbreviation && module.options.fuzzy == value.fuzzy);
    CHECK(ime_set_enabled(false, &error));
    expect_options(value);
    expect_saved_options(value);
    CHECK(ime_set_enabled(true, &error));
    expect_options(value);
    expect_saved_options(value);
    PinyinOptions live = {.fuzzy = PINYIN_FUZZY_N_L, .typography = true};
    module.options = live;
    CHECK(ime_init(&error) && ime_enabled());
    expect_options(live);
    expect_saved_options(value);
    CHECK(ime_set_options(live, &error));
    expect_saved_options(live);
    Config cfg = {0};
    const char *saved;
    size_t saved_length;
    CHECK(config_load(&cfg, path));
    CHECK(config_get(&cfg, "skip_save_confirmation", &saved, &saved_length) &&
        saved_length == 1 && saved[0] == '1');
    config_free(&cfg);
}

static void test_options_failure(void) {
    const char *error;
    PinyinOptions previous = *ime_options();
    PinyinOptions value = {!previous.abbreviation, previous.fuzzy ^ PINYIN_FUZZY_F_H,
        !previous.punctuation, !previous.prediction, !previous.typography, !previous.clipboard};
    char temporary[FILENAME_MAX];
    join(temporary, preferences, "nconfig.cfg.nconfig.tmp");
    write_text(temporary, "previous recovery file");
    CHECK(!ime_set_options(value, &error) && strstr(error, "not saved"));
    expect_options(previous);
    expect_saved_options(previous);
    CHECK(module.options.abbreviation == previous.abbreviation && module.options.fuzzy == previous.fuzzy);
    CHECK(module.options.punctuation == previous.punctuation);
    CHECK(unlink(temporary) == 0);
    rejected = PINYIN_SYSTEM_CONFIGURE;
    CHECK(!ime_set_options(value, &error) && !strcmp(error, "Module control rejected"));
    expect_options(previous);
    expect_saved_options(previous);

    char path[FILENAME_MAX];
    join(path, preferences, "nconfig.cfg");
    CHECK(unlink(path) == 0);
    CHECK(!ime_set_options(value, &error) && !strcmp(error, "Module control rejected"));
    CHECK(access(path, F_OK) != 0);
    external_edit = "system_pinyin=0\nvendor.flag=keep\n";
    CHECK(!ime_set_options(value, &error) && strstr(error, "could not restore saved settings"));
    CHECK(strstr(error, "Module control rejected") && strstr(error, "changed on disk"));
    expect_setting("0");
    expect_options(previous);
    external_edit = NULL;
    rejected = -1;
    setting("system_pinyin=1\nvendor.flag=keep\n");
    CHECK(ime_set_options(previous, &error));
}

static void test_clipboard_failure(void) {
    const char *error;
    PinyinOptions off = *ime_options(), on = off;
    on.clipboard = true;
    char temporary[FILENAME_MAX], text[64];
    join(temporary, preferences, "nconfig.cfg.nconfig.tmp");
    PinyinSystemRequest send = {.action = PINYIN_SYSTEM_SEND, .clipboard = "private", .length = 7};
    CHECK(pinyin_control(app, &send));
    strcpy(native_clip, "OS");
    write_text(temporary, "previous recovery file");
    CHECK(!ime_set_options(on, &error) && strstr(error, "Recovery file exists"));
    CHECK(ime_selection(text, sizeof(text)) && !strcmp(text, "private"));
    CHECK(!strcmp(native_clip, "OS"));
    CHECK(unlink(temporary) == 0);

    CHECK(ime_set_options(on, &error));
    CHECK(pinyin_control(app, &send));
    send.clipboard = "最新";
    send.length = strlen(send.clipboard);
    CHECK(pinyin_control(app, &send));
    write_text(temporary, "previous recovery file");
    CHECK(!ime_set_options(off, &error) && strstr(error, "not saved"));
    expect_options(on);
    expect_saved_options(on);
    PinyinClipboard clips;
    PinyinSystemRequest read = {.action = PINYIN_SYSTEM_READ, .history = &clips};
    CHECK(pinyin_control(app, &read) && clips.count == 2);
    CHECK(!strcmp(clips.text[0], "最新") && !strcmp(clips.text[1], "private"));
    CHECK(!strcmp(native_clip, "最新"));
    CHECK(unlink(temporary) == 0);

    const char original[] = "# saved separately\r\nsystem_pinyin=1\r\nvendor.flag=keep";
    setting(original);
    rejected = PINYIN_SYSTEM_CONFIGURE;
    CHECK(!ime_set_options(off, &error) && !strcmp(error, "Module control rejected"));
    expect_options(on);
    CHECK(pinyin_control(app, &read) && clips.count == 2 && !strcmp(native_clip, "最新"));
    char path[FILENAME_MAX];
    Config cfg = {0};
    join(path, preferences, "nconfig.cfg");
    CHECK(config_load(&cfg, path) && cfg.length == sizeof(original) - 1);
    CHECK(!memcmp(cfg.text, original, cfg.length));
    config_free(&cfg);
    rejected = -1;
    CHECK(ime_set_options(off, &error) && !error);
    CHECK(!ime_selection(text, sizeof(text)) && !native_clip[0]);
    expect_saved_options(off);
}

static void test_live_migration(void) {
    char path[FILENAME_MAX], legacy[FILENAME_MAX];
    const char *error;
    unsigned enables = calls[PINYIN_SYSTEM_ENABLE];
    join(path, preferences, "nconfig.cfg");
    join(legacy, root, "nconfig.cfg");
    CHECK(rename(path, legacy) == 0);
    CHECK(ime_init(&error) && !error && ime_enabled());
    CHECK(calls[PINYIN_SYSTEM_ENABLE] == enables);
    CHECK(access(legacy, F_OK) != 0);
    expect_setting("1");
}

static void test_reload(void) {
    const char *error;
    unsigned enables = calls[PINYIN_SYSTEM_ENABLE];
    setting("system_pinyin=0\nvendor.flag=keep\n");
    CHECK(ime_init(&error) && ime_enabled());
    CHECK(calls[PINYIN_SYSTEM_ENABLE] == enables);
    expect_setting("0");
    CHECK(ime_set_enabled(true, &error));
    expect_setting("1");
    char path[FILENAME_MAX];
    join(path, preferences, "nconfig.cfg");
    CHECK(unlink(path) == 0 && mkdir(path, 0700) == 0);
    CHECK(ime_init(&error) && ime_enabled() && module.foreground);
    CHECK(rmdir(path) == 0);
    setting("system_pinyin=1\nvendor.flag=keep\n");
    module.enabled = false;
    enables = calls[PINYIN_SYSTEM_ENABLE];
    CHECK(ime_init(&error) && !ime_enabled());
    CHECK(calls[PINYIN_SYSTEM_ENABLE] == enables);
    module.installed = false;
    CHECK(ime_init(&error) && ime_enabled());
    CHECK(calls[PINYIN_SYSTEM_ENABLE] == enables + 1);
    CHECK(module.foreground);
}

static void test_save_failure(void) {
    const char *error;
    char temporary[FILENAME_MAX];
    join(temporary, preferences, "nconfig.cfg.nconfig.tmp");
    CHECK(ime_set_enabled(false, &error));
    expect_setting("0");
    write_text(temporary, "previous recovery file");
    CHECK(!ime_set_enabled(true, &error));
    CHECK(!ime_enabled() && !module.enabled && strstr(error, "not saved"));
    expect_setting("0");
    CHECK(unlink(temporary) == 0);
    CHECK(ime_set_enabled(true, &error));
    write_text(temporary, "previous recovery file");
    CHECK(!ime_set_enabled(false, &error));
    CHECK(!ime_enabled() && !module.enabled && strstr(error, "Disabled for this session"));
    expect_setting("1");
    CHECK(unlink(temporary) == 0);
    CHECK(ime_init(&error) && !ime_enabled());
}

static void test_load_failure(void) {
    const char *error;
    CHECK(ime_set_enabled(true, &error));
    rejected = PINYIN_SYSTEM_DISABLE;
    CHECK(!ime_set_enabled(false, &error) && !strcmp(error, "Module control rejected"));
    CHECK(ime_enabled() && module.enabled);
    expect_setting("1");
    rejected = PINYIN_SYSTEM_SUSPEND;
    CHECK(!ime_init(&error) && !strcmp(ime_issue(), "Module control rejected"));
    rejected = -1;
    CHECK(ime_init(&error) && ime_enabled() && !ime_issue());
}

static void test_phrases(void) {
    PinyinPhrases list;
    char path[FILENAME_MAX], temporary[FILENAME_MAX], text[64];
    const char *error;
    join(path, preferences, PINYIN_PHRASE_FILE);
    join(temporary, preferences, PINYIN_PHRASE_FILE ".nconfig.tmp");
    CHECK(pinyin_phrases_load(&list, root) && !list.count);
    PinyinSystemRequest sent = {.action = PINYIN_SYSTEM_SEND, .clipboard = "我的短语",
        .length = strlen("我的短语"), .language = UI_CHINESE};
    CHECK(pinyin_control(app, &sent) && sent.enabled);
    CHECK(!ime_selection(text, 4));
    CHECK(ime_selection(text, sizeof(text)) && !strcmp(text, "我的短语"));
    CHECK(access(path, F_OK) != 0);
    CHECK(pinyin_phrase_add(&list, (PinyinPhrase){"WDDY", "我的短语"}));
    CHECK(pinyin_phrase_add(&list, (PinyinPhrase){"wddy", "我的电影"}));
    CHECK(ime_save_phrases(&list, &error) && !error);
    CHECK(live.count == 2 && !strcmp(live.items[0].text, "我的电影"));
    CHECK(pinyin_phrase_add(&list, list.items[1]));
    CHECK(ime_save_phrases(&list, &error));
    CHECK(live.count == 2 && !strcmp(live.items[0].text, "我的短语"));
    pinyin_phrase_remove(&list, 0);
    write_text(temporary, "recover");
    CHECK(!ime_save_phrases(&list, &error) && error && live.count == 2);
    CHECK(unlink(temporary) == 0);
    CHECK(ime_save_phrases(&list, &error) && live.count == 1);
    CHECK(pinyin_phrases_load(&list, root) && list.count == 1);
    CHECK(!strcmp(list.items[0].text, "我的电影") && !strcmp(list.items[0].key, "wddy"));
    rejected = PINYIN_SYSTEM_PHRASES;
    CHECK(pinyin_phrase_add(&list, (PinyinPhrase){"x", "测试"}));
    CHECK(!ime_save_phrases(&list, &error) && strstr(error, "saved"));
    CHECK(pinyin_phrases_load(&list, root) && list.count == 2 && live.count == 1);
    rejected = -1;
    pinyin_phrase_remove(&list, 0);
    CHECK(ime_set_enabled(false, &error));
    unsigned reloads = calls[PINYIN_SYSTEM_PHRASES];
    pinyin_phrase_remove(&list, 0);
    CHECK(ime_save_phrases(&list, &error) && calls[PINYIN_SYSTEM_PHRASES] == reloads);
    CHECK(pinyin_phrases_load(&list, root) && !list.count);
    CHECK(!pinyin_control(app, &sent));
    write_text(path, "hi\t你好\r\nHI\t你好\nhi\t# = 1");
    CHECK(pinyin_phrases_load(&list, root) && list.count == 2);
    CHECK(!strcmp(list.items[1].text, "# = 1"));
    write_text(path, "hi\t你好\ninvalid row");
    CHECK(!pinyin_phrases_load(&list, root) && !list.count);
    CHECK(unlink(path) == 0);
    CHECK(ime_set_enabled(true, &error));
}

static void test_vocabulary(void) {
    PinyinPhrases list = {0};
    char path[FILENAME_MAX], temporary[FILENAME_MAX];
    const char *error;
    join(path, root, "vocabulary.txt.tns");
    CHECK(pinyin_phrase_add(&list, (PinyinPhrase){"hi", "你好"}));
    CHECK(!pinyin_phrases_import(&list, path));
    write_text(path, "HI\t你好\r\nhi\t您好\r\nx\t一句话\ninvalid");
    CHECK(!pinyin_phrases_import(&list, path) && list.count == 1 && !strcmp(list.items[0].text, "你好"));
    write_text(path, "\xef\xbb\xbfHI\t你好\r\nhi\t您好\r\nx\t一句话");
    CHECK(pinyin_phrases_import(&list, path) && list.count == 3);
    CHECK(!strcmp(list.items[0].text, "你好") && !strcmp(list.items[1].text, "您好"));
    CHECK(ime_save_phrases(&list, &error) && live.count == 3);
    pinyin_phrase_remove(&list, 1);
    CHECK(ime_export_phrases(&list, path, &error) && live.count == 3);
    list.count = 0;
    CHECK(pinyin_phrases_import(&list, path) && list.count == 2);
    CHECK(!strcmp(list.items[0].text, "你好") && !strcmp(list.items[1].text, "一句话"));

    PinyinLearning cache;
    pinyin_learning_load(&cache, root, false);
    CHECK(cache.path[0] && !cache.count);
    cache.items[0] = (PinyinLearned){.phrase = {"nihao", "泥号"}, .boundaries = 2};
    cache.items[1] = (PinyinLearned){.phrase = {"nh", "你好"}, .boundaries = 1,
        .options = PINYIN_LEARN_ABBREVIATION};
    cache.count = 2;
    CHECK(ime_save_learning(&cache, &error) && learned.count == 2);
    pinyin_forget(&cache, 0);
    join(temporary, preferences, PINYIN_LEARNING_FILE ".nconfig.tmp");
    write_text(temporary, "recover");
    CHECK(!ime_save_learning(&cache, &error) && error && learned.count == 2);
    CHECK(unlink(temporary) == 0);
    CHECK(ime_save_learning(&cache, &error) && learned.count == 1);
    CHECK(!strcmp(learned.items[0].phrase.key, "nh") && learned.items[0].boundaries == 1 &&
        learned.items[0].options == PINYIN_LEARN_ABBREVIATION);
    cache.count = 0;
    CHECK(ime_save_learning(&cache, &error) && !learned.count && live.count == 3);
    pinyin_learning_load(&cache, root, false);
    CHECK(!cache.count && !cache.records && pinyin_phrases_load(&list, root) && list.count == 3);
    for (unsigned i = list.count; i < PINYIN_PHRASE_LIMIT - 1; ++i) {
        PinyinPhrase phrase = {.key = "x"};
        snprintf(phrase.text, sizeof(phrase.text), "entry %u", i);
        CHECK(pinyin_phrase_add(&list, phrase));
    }
    write_text(path, "one\t一\ntwo\t二\n");
    CHECK(!pinyin_phrases_import(&list, path) && list.count == PINYIN_PHRASE_LIMIT - 1);
    CHECK(!strcmp(list.items[list.count - 1].text, "一句话"));
    CHECK(pinyin_phrases_load(&list, root) && list.count == 3);
}

static void test_shared_file(void) {
    const char *error;
    ImeHost host = {0};
    editor_host = &host;
    CHECK(ime_available(app));
    CHECK(ime_run(app, &host) == 1 && !strcmp(loaded, shared));
    editor_result = 2;
    CHECK(ime_run(app, &host) == -1);
    editor_result = 0;
    CHECK(ime_run(app, &host) == 0);
    write_text(sibling, "sibling module fixture");
    CHECK(ime_init(&error) && !strcmp(loaded, sibling));
    CHECK(ime_run(app, &host) == 0 && !strcmp(loaded, sibling));
    CHECK(unlink(shared) == 0);
    CHECK(ime_available(app));
    CHECK(ime_run(app, &host) == 0 && !strcmp(loaded, sibling));
    CHECK(unlink(sibling) == 0);
    CHECK(!ime_available(app) && ime_run(app, &host) == -1);
    CHECK(!ime_set_enabled(false, &error) && strstr(error, "nedit-pinyin.tns"));
    CHECK(module.enabled);
}

int main(void) {
    CHECK(getcwd(cwd, sizeof(cwd)) != NULL);
    CHECK(mkdtemp(root) != NULL);
    CHECK(atexit(cleanup) == 0);
    join(preferences, root, "ndless/nkits");
    join(app, root, "Apps");
    CHECK(mkdir(app, 0700) == 0);
    join(shared, root, "nedit-pinyin.tns");
    join(sibling, app, "nedit-pinyin.tns");
    CHECK(chdir(app) == 0);
    test_migration();
    test_missing();
    test_enable();
    test_live_migration();
    test_reload();
    test_options();
    test_options_failure();
    test_clipboard_failure();
    test_save_failure();
    test_load_failure();
    test_phrases();
    test_vocabulary();
    test_shared_file();
    puts("nConfig shared IME tests passed");
    return 0;
}
