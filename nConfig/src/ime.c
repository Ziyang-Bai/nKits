#include "ime.h"
#include "config.h"
#include "files.h"
#include "common/browser.h"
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
    PinyinSystemRequest call = {.action = action, .options = options};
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

static bool settings_path(char path[FILENAME_MAX], const char **error) {
    char legacy[FILENAME_MAX];
    const char *documents = config_documents(get_documents_dir());
    if (!browser_join_path(legacy, sizeof(legacy), documents, "nconfig.cfg") ||
        !config_path(path, FILENAME_MAX, documents, "nconfig.cfg", legacy))
        return fail("Could not prepare system input settings", error);
    return true;
}

static bool settings(bool *value, bool save, bool save_options, const char **error) {
    char path[FILENAME_MAX];
    if (!settings_path(path, error)) return false;
    Config cfg = {0};
    bool ok = config_load(&cfg, path);
    if (ok && cfg.readonly) ok = false;
    if (ok && save) {
        if (!save_options) ok = config_set(&cfg, "system_pinyin", *value ? "1" : "0");
        else {
            ok = config_set(&cfg, PINYIN_ABBREVIATION_KEY, options.abbreviation ? "1" : "0");
            for (unsigned i = 0; ok && i < PINYIN_FUZZY_COUNT; ++i)
                ok = config_set(&cfg, pinyin_fuzzy_pairs[i].key,
                    options.fuzzy & pinyin_fuzzy_pairs[i].flag ? "1" : "0");
        }
        if (ok) ok = config_save(&cfg);
    } else if (ok) {
        const char *text;
        size_t length;
        *value = config_get(&cfg, "system_pinyin", &text, &length) &&
            length == 1 && text[0] == '1';
        options.abbreviation = config_get(&cfg, PINYIN_ABBREVIATION_KEY, &text, &length) &&
            length == 1 && text[0] == '1';
        options.fuzzy = 0;
        for (unsigned i = 0; i < PINYIN_FUZZY_COUNT; ++i)
            if (config_get(&cfg, pinyin_fuzzy_pairs[i].key, &text, &length) &&
                length == 1 && text[0] == '1')
                options.fuzzy |= pinyin_fuzzy_pairs[i].flag;
    }
    if (!ok) fail(cfg.error, error);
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
        if (!settings(&saved, false, false, error)) return false;
        return saved ? fail(issue, error) : true;
    }
    if (!request(PINYIN_SYSTEM_SUSPEND, error)) {
        char detail[sizeof(last_error)];
        snprintf(detail, sizeof(detail), "%s", *error);
        const char *settings_error;
        settings(&saved, false, false, &settings_error);
        snprintf(issue, sizeof(issue), "%.159s", detail);
        fail(detail, error);
        return false;
    }
    if (installed) {
        const char *settings_error;
        settings_path(path, &settings_error);
        *error = NULL;
        return true;
    }
    if (!settings(&saved, false, false, error)) return false;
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
    if (settings(&value, true, false, error)) return true;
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
    PinyinOptions previous = options;
    options = value;
    if (installed && !request(PINYIN_SYSTEM_CONFIGURE, error)) {
        options = previous;
        return false;
    }
    if (settings(&enabled, true, true, error)) return true;
    char detail[sizeof(last_error)];
    snprintf(detail, sizeof(detail), "%s", *error);
    options = previous;
    if (installed) {
        const char *rollback_error;
        if (!request(PINYIN_SYSTEM_CONFIGURE, &rollback_error)) {
            options = value;
            char rollback[160];
            snprintf(rollback, sizeof(rollback), "%.159s", rollback_error);
            snprintf(last_error, sizeof(last_error),
                "Pinyin settings were not saved; could not restore live settings: %.159s; %.300s",
                rollback, detail);
            *error = last_error;
            return false;
        }
    }
    snprintf(last_error, sizeof(last_error), "Pinyin settings were not saved: %.300s", detail);
    *error = last_error;
    return false;
}

bool ime_selection(char *text, size_t capacity) {
    PinyinSystemRequest call = {
        .action = PINYIN_SYSTEM_READ, .clipboard = text, .length = capacity
    };
    return enabled && pinyin_control(directory, &call) && call.enabled && call.length;
}

bool ime_save_phrases(const PinyinPhrases *list, const char **error) {
    char path[FILENAME_MAX];
    *error = NULL;
    if (!config_path(path, sizeof(path), config_documents(get_documents_dir()), PINYIN_PHRASE_FILE, NULL))
        return fail("Could not prepare the personal phrase file", error);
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
    if (!saved) return fail(last_error, error);
    if (enabled && !request(PINYIN_SYSTEM_PHRASES, error))
        return fail("Personal phrases saved; live reload failed", error);
    return true;
}

void ime_foreground(bool foreground) {
    if (!installed) return;
    const char *error;
    if (!request(foreground ? PINYIN_SYSTEM_SUSPEND : PINYIN_SYSTEM_RESUME, &error))
        snprintf(issue, sizeof(issue), "%.159s", error);
}
