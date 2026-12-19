#include "engine.h"
#include "system.h"
#include "common/browser.h"
#include "common/config_path.h"

#include <libndls.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static PinyinOptions load_options(void) {
    PinyinOptions options = {0};
    char path[FILENAME_MAX];
    if (!browser_join_path(path, sizeof(path), config_documents(get_documents_dir()),
                           "ndless/nkits/nconfig.cfg")) return options;
    cfg_open_file(path);
    const char *value = cfg_get(PINYIN_ABBREVIATION_KEY);
    options.abbreviation = value && !strcmp(value, "1");
    value = cfg_get(PINYIN_PREDICTION_KEY);
    options.prediction = value && !strcmp(value, "1");
    value = cfg_get(PINYIN_TYPOGRAPHY_KEY);
    options.typography = value && !strcmp(value, "1");
    for (unsigned i = 0; i < PINYIN_FUZZY_COUNT; ++i) {
        value = cfg_get(pinyin_fuzzy_pairs[i].key);
        if (value && !strcmp(value, "1")) options.fuzzy |= pinyin_fuzzy_pairs[i].flag;
    }
    cfg_close();
    return options;
}

int main(int argc, char **argv) {
    uintptr_t control = pinyin_system_argument(argc, argv);
    if (control) {
        bool retained = pinyin_system_retained();
        int result = pinyin_system_request((PinyinSystemRequest *)control);
        if (!retained && pinyin_system_retained()) _exit(result);
        return result;
    }
    uintptr_t address = pinyin_argument(argc, argv);
    ImeHost *host;
    if (!address) {
        if (nl_isstartup()) return 0;
        show_msgbox("nEdit Pinyin " NKITS_VERSION,
            "Install nedit-pinyin.tns in the documents root, shared by nEdit and nConfig. "
            "It may also be placed beside either application. "
            "In nEdit, press Flag to switch input methods. "
            "Use nConfig to enable system-wide input. "
            "Choose a prefix to continue with the remaining syllables. "
            "Selections are learned locally in ndless/nkits/pinyin.learn.\n"
            NKITS_STAGE " / " NKITS_COMMIT);
        return -1;
    }
    host = (ImeHost *)address;
    /* The synchronous native caller owns this host until pinyin_run returns. */
    PinyinOptions options = load_options();
    pinyin_phrases_load(&pinyin_phrases, get_documents_dir());
    PinyinLearning *shared = pinyin_system_learning();
    if (shared) pinyin_learning = shared;
    else pinyin_learning_load(pinyin_learning, get_documents_dir(), false);
    return pinyin_run(host, &options);
}
