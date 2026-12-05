#include "ui.h"
#include "ime.h"
#include "../../common/ui.h"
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
    bool initialized = ime_init(&error);
    int status = 0;
    if (startup) {
        if (!initialized) status = 1;
    } else {
        if (!initialized) {
            ui_message(ui_text("System Pinyin", "系统拼音", "System Pinyin"), error);
            wait_no_key_pressed();
        }
        status = nconfig_run(self);
    }
    if (!startup) wait_no_key_pressed();
    ime_foreground(false);
    return status;
}
