#include "settings.h"
#include "config.h"
#include "common/browser.h"
#include "common/config_path.h"

#include <libndls.h>
#include <stdio.h>

static char issue[FILENAME_MAX + 160];

bool settings_flag(const char *key, bool *value, bool write, const char **error) {
    char path[FILENAME_MAX], legacy[FILENAME_MAX];
    const char *documents = config_documents(get_documents_dir());
    if (!browser_join_path(legacy, sizeof(legacy), documents, "nconfig.cfg") ||
        !config_path(path, sizeof(path), documents, "nconfig.cfg", legacy)) {
        *error = "Could not prepare nConfig settings";
        return false;
    }
    Config cfg = {0};
    bool ok = config_load(&cfg, path) && !cfg.readonly;
    if (ok && write) {
        ok = config_set(&cfg, key, *value ? "1" : "0") && config_save(&cfg);
    } else if (ok) {
        const char *text;
        size_t length;
        *value = config_get(&cfg, key, &text, &length) && length == 1 && text[0] == '1';
    }
    if (!ok) {
        snprintf(issue, sizeof(issue), "%s", cfg.error);
        *error = issue;
    }
    config_free(&cfg);
    return ok;
}
