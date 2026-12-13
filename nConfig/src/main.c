#include "ui.h"
#include "ime.h"
#include "save.h"
#include "power.h"
#include "documents.h"
#include "quick.h"
#include "../../common/language.h"
#include "../../common/browser.h"

#include <libndls.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char **argv) {
    char self[FILENAME_MAX], directory[FILENAME_MAX];
    if (argc < 1 || !argv[0]) return 1;
    if (argv[0][0] == '/') {
        if (strlen(argv[0]) >= sizeof(self)) return 1;
        strcpy(self, argv[0]);
    } else if (!getcwd(directory, sizeof(directory)) ||
               !browser_join_path(self, sizeof(self), directory, argv[0])) return 1;
    enable_relative_paths(argv);
    ui_language_init();
    bool startup = nl_isstartup();
    const char *error;
    int status = 0;
    if (!ime_init(&error)) {
        if (startup) status = 1;
        else nconfig_error(error);
    }
    if (!save_init(&error)) {
        if (startup) status = 1;
        else nconfig_error(error);
    }
    if (!power_init(&error)) {
        if (startup) status = 1;
        else nconfig_error(error);
    }
    if (!documents_init(&error)) {
        if (startup) status = 1;
        else nconfig_error(error);
    }
    if (!launcher_init(&error)) {
        if (startup) status = 1;
        else nconfig_error(error);
    }
    if (!startup) status = nconfig_run(self);
    if (!startup) wait_no_key_pressed();
    ime_foreground(false);
    if (save_retained() || power_retained() || documents_retained() || launcher_retained()) {
        nl_set_resident();
        _exit(status);
    }
    return status;
}
