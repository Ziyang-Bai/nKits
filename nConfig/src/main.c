#include "ui.h"
#include "ime.h"
#include "save.h"
#include "power.h"
#include "battery.h"
#include "drag.h"
#include "touch_rate.h"
#include "recent.h"
#include "documents.h"
#include "quick.h"
#include "monitor.h"
#include "sleep.h"
#include "autosave.h"
#include "../../common/language.h"

#include <libndls.h>
#include <stdio.h>
#include <unistd.h>

int main(int argc, char **argv) {
    char directory[FILENAME_MAX];
    if (argc < 1 || !argv[0]) return 1;
    bool startup = nl_isstartup();
    if (startup && !getcwd(directory, sizeof(directory))) return 1;
    enable_relative_paths(argv);
    ui_language_init();
    const char *error;
    int status = 0;
    static bool (*const init[])(const char **) = {
        monitor_init, ime_init, save_init, autosave_init, power_init, sleep_init,
        battery_init, documents_init, launcher_init, drag_init, touch_rate_init, recent_init
    };
    for (unsigned i = 0; i < sizeof(init) / sizeof(init[0]); ++i) {
        if (init[i](&error)) continue;
        if (startup) status = 1;
        else nconfig_error(error);
    }
    if (!startup) {
        status = nconfig_run();
        wait_no_key_pressed();
    }
    ime_foreground(false);
    /* Ndless continues its startup scan with paths relative to this directory. */
    if (startup && chdir(directory)) status = 1;
    if (monitor_retained() || save_retained() || autosave_retained() || power_retained() || battery_retained() ||
        documents_retained() || launcher_retained() || recent_retained()) {
        nl_set_resident();
        _exit(status);
    }
    return status;
}
