#include "settings.h"
#include "common/browser.h"
#include "common/config_path.h"

#include <libndls.h>
#include <limits.h>
#include <stdio.h>

static char issue[FILENAME_MAX + 160];

bool settings_path(char path[FILENAME_MAX]) {
    char legacy[FILENAME_MAX];
    const char *documents = config_documents(get_documents_dir());
    return browser_join_path(legacy, sizeof(legacy), documents, "nconfig.cfg") &&
        config_path(path, FILENAME_MAX, documents, "nconfig.cfg", legacy);
}

bool settings_load(Config *cfg) {
    char path[FILENAME_MAX];
    if (!settings_path(path)) {
        snprintf(cfg->error, sizeof(cfg->error), "Could not prepare nConfig settings");
        return false;
    }
    return config_load(cfg, path) && !cfg->readonly;
}

bool settings_get_flag(const Config *cfg, const char *key) {
    const char *text;
    size_t length;
    return config_get(cfg, key, &text, &length) && length == 1 && text[0] == '1';
}

static bool setting(const char *key, unsigned *value, bool flag, bool write, const char **error) {
    Config cfg = {0};
    bool ok = settings_load(&cfg);
    if (ok && write) {
        char number[12];
        snprintf(number, sizeof(number), "%u", *value);
        ok = config_set(&cfg, key, number) && config_save(&cfg);
    } else if (ok && flag) {
        *value = settings_get_flag(&cfg, key);
    } else if (ok) {
        const char *text;
        size_t length;
        if (config_get(&cfg, key, &text, &length)) {
            unsigned number = 0;
            ok = length > 0;
            for (size_t i = 0; i < length; ++i) {
                unsigned digit = text[i] - '0';
                if (digit > 9 || number > (UINT_MAX - digit) / 10) {
                    ok = false;
                    break;
                }
                number = number * 10 + digit;
            }
            if (ok) *value = number;
            else snprintf(cfg.error, sizeof(cfg.error), "Invalid setting: %s", key);
        }
    }
    if (!ok) {
        snprintf(issue, sizeof(issue), "%s", cfg.error);
        *error = issue;
    }
    config_free(&cfg);
    return ok;
}

bool settings_flag(const char *key, bool *value, bool write, const char **error) {
    unsigned number = write && *value;
    if (!setting(key, &number, true, write, error)) return false;
    *value = number != 0;
    return true;
}

bool settings_number(const char *key, unsigned *value, bool write, const char **error) {
    return setting(key, value, false, write, error);
}
