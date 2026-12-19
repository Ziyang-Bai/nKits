#include "ime.h"
#include "files.h"
#include "settings.h"
#include "common/config_path.h"
#include "nEdit/pinyin/loader.h"
#include "nEdit/pinyin/system.h"

#include <libndls.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static bool installed, enabled;
static PinyinOptions options;
static char directory[FILENAME_MAX], last_error[FILENAME_MAX + 160], issue[160];

static bool fail(const char *message, const char **error) {
    if (message != last_error) snprintf(last_error, sizeof(last_error), "%s", message);
    *error = last_error;
    return false;
}

static bool request(PinyinSystemAction action, const char **error) {
    PinyinSystemRequest call = {.action = action, .options = options, .language = ui_language()};
    if (!pinyin_control(directory, &call)) {
        if (!call.abi)
            return fail("Install nedit-pinyin.tns beside nConfig or at the documents root", error);
        return fail(call.error[0] ? call.error : "Could not load the system Pinyin module", error);
    }
    installed = call.installed;
    enabled = call.enabled;
    if (installed) options = call.options;
    *error = NULL;
    return true;
}

static bool load_settings(bool *saved, const char **error) {
    Config cfg = {0};
    bool ok = settings_load(&cfg);
    if (ok) {
        *saved = settings_get_flag(&cfg, "system_pinyin");
        options.abbreviation = settings_get_flag(&cfg, PINYIN_ABBREVIATION_KEY);
        options.punctuation = settings_get_flag(&cfg, PINYIN_PUNCTUATION_KEY);
        options.prediction = settings_get_flag(&cfg, PINYIN_PREDICTION_KEY);
        options.typography = settings_get_flag(&cfg, PINYIN_TYPOGRAPHY_KEY);
        options.clipboard = settings_get_flag(&cfg, PINYIN_CLIPBOARD_KEY);
        options.fuzzy = 0;
        for (unsigned i = 0; i < PINYIN_FUZZY_COUNT; ++i)
            if (settings_get_flag(&cfg, pinyin_fuzzy_pairs[i].key))
                options.fuzzy |= pinyin_fuzzy_pairs[i].flag;
    } else fail(cfg.error, error);
    config_free(&cfg);
    return ok;
}

bool ime_init(const char **error) {
    *error = NULL;
    installed = enabled = false;
    options = (PinyinOptions){0};
    issue[0] = '\0';
    if (!getcwd(directory, sizeof(directory)))
        return fail("Could not locate nConfig's directory", error);
    bool saved = false;
    char path[FILENAME_MAX];
    if (!pinyin_module_path(path, sizeof(path), directory)) {
        snprintf(issue, sizeof(issue), "%s", "Install nedit-pinyin.tns beside nConfig or at the documents root");
        if (!load_settings(&saved, error)) return false;
        return saved ? fail(issue, error) : true;
    }
    if (!request(PINYIN_SYSTEM_SUSPEND, error)) {
        char detail[sizeof(last_error)];
        snprintf(detail, sizeof(detail), "%s", *error);
        const char *settings_error;
        load_settings(&saved, &settings_error);
        snprintf(issue, sizeof(issue), "%.159s", detail);
        fail(detail, error);
        return false;
    }
    if (installed) {
        settings_path(path);
        *error = NULL;
        return true;
    }
    if (!load_settings(&saved, error)) return false;
    if (saved && !request(PINYIN_SYSTEM_ENABLE, error)) return false;
    return true;
}

const char *ime_issue(void) {
    return issue[0] ? issue : NULL;
}

bool ime_enabled(void) {
    return enabled;
}

bool ime_set_enabled(bool value, const char **error) {
    *error = NULL;
    bool previous = enabled;
    if (!request(value ? PINYIN_SYSTEM_ENABLE : PINYIN_SYSTEM_DISABLE, error)) return false;
    if (settings_flag("system_pinyin", &value, true, error)) return true;
    char detail[sizeof(last_error)];
    snprintf(detail, sizeof(detail), "%s", *error);
    if (value && !previous) {
        const char *rollback_error;
        if (!request(PINYIN_SYSTEM_DISABLE, &rollback_error)) {
            snprintf(last_error, sizeof(last_error), "Enabled for this session; settings were not saved: %.300s", detail);
            *error = last_error;
            return false;
        }
    }
    if (!enabled)
        snprintf(last_error, sizeof(last_error), "Disabled for this session; settings were not saved: %.300s", detail);
    else
        snprintf(last_error, sizeof(last_error), "%s", detail);
    *error = last_error;
    return false;
}

const PinyinOptions *ime_options(void) {
    return &options;
}

bool ime_set_options(PinyinOptions value, const char **error) {
    *error = NULL;
    Config cfg = {0};
    bool ok = settings_load(&cfg) &&
        config_set(&cfg, PINYIN_ABBREVIATION_KEY, value.abbreviation ? "1" : "0") &&
        config_set(&cfg, PINYIN_PUNCTUATION_KEY, value.punctuation ? "1" : "0") &&
        config_set(&cfg, PINYIN_PREDICTION_KEY, value.prediction ? "1" : "0") &&
        config_set(&cfg, PINYIN_TYPOGRAPHY_KEY, value.typography ? "1" : "0") &&
        config_set(&cfg, PINYIN_CLIPBOARD_KEY, value.clipboard ? "1" : "0");
    for (unsigned i = 0; ok && i < PINYIN_FUZZY_COUNT; ++i)
        ok = config_set(&cfg, pinyin_fuzzy_pairs[i].key,
            value.fuzzy & pinyin_fuzzy_pairs[i].flag ? "1" : "0");

    /* Changing clipboard mode clears history and may clear the OS clipboard. */
    if (!ok || !config_write(&cfg)) {
        snprintf(last_error, sizeof(last_error), "Pinyin settings were not saved: %.300s", cfg.error);
        *error = last_error;
        config_free(&cfg);
        return false;
    }
    PinyinOptions previous = options;
    options = value;
    if (installed && !request(PINYIN_SYSTEM_CONFIGURE, error)) {
        options = previous;
        if (!config_restore(&cfg)) {
            char detail[160];
            snprintf(detail, sizeof(detail), "%.159s", *error);
            snprintf(last_error, sizeof(last_error),
                "Pinyin settings rejected; could not restore saved settings: %.159s; %.300s",
                detail, cfg.error);
            *error = last_error;
        }
        ok = false;
    }
    config_free(&cfg);
    return ok;
}

bool ime_selection(char *text, size_t capacity) {
    PinyinSystemRequest call = {
        .action = PINYIN_SYSTEM_READ, .clipboard = text, .length = capacity
    };
    return enabled && pinyin_control(directory, &call) && call.enabled && call.length;
}

bool ime_export_phrases(const PinyinPhrases *list, const char *path, const char **error) {
    *error = NULL;
    size_t size = 0;
    for (unsigned i = 0; i < list->count; ++i)
        size += strlen(list->items[i].key) + strlen(list->items[i].text) + 2;
    char *data = malloc(size + 1);
    if (!data) return fail("Not enough memory", error);
    char *p = data;
    for (unsigned i = 0; i < list->count; ++i) {
        const PinyinPhrase *phrase = &list->items[i];
        p += sprintf(p, "%s\t%s\n", phrase->key, phrase->text);
    }
    bool saved = files_save(path, data, size, last_error, sizeof(last_error));
    free(data);
    return saved || fail(last_error, error);
}

static bool reload_phrases(const char **error) {
    if (enabled && !request(PINYIN_SYSTEM_PHRASES, error))
        return fail("Personal phrases saved; live reload failed", error);
    return true;
}

bool ime_save_phrases(const PinyinPhrases *list, const char **error) {
    char path[FILENAME_MAX];
    if (!config_path(path, sizeof(path), config_documents(get_documents_dir()), PINYIN_PHRASE_FILE, NULL))
        return fail("Could not prepare the personal phrase file", error);
    return ime_export_phrases(list, path, error) && reload_phrases(error);
}

bool ime_save_learning(const PinyinLearning *learning, const char **error) {
    *error = NULL;
    if (!files_save(learning->path, learning->items, learning->count * sizeof(*learning->items),
                    last_error, sizeof(last_error))) return fail(last_error, error);
    return reload_phrases(error);
}

void ime_foreground(bool foreground) {
    if (!installed) return;
    const char *error;
    if (!request(foreground ? PINYIN_SYSTEM_SUSPEND : PINYIN_SYSTEM_RESUME, &error))
        snprintf(issue, sizeof(issue), "%.159s", error);
}
