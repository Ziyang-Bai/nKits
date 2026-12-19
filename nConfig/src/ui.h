#ifndef NCONFIG_UI_H
#define NCONFIG_UI_H

#include "../../common/ui.h"

static inline bool nconfig_confirm(const char *title, const char *body, const char *action) {
    int answer = ui_confirm(title, body, action, ui_text("Cancel", "取消", "Annuler"));
    wait_no_key_pressed();
    return answer == 1;
}

int nconfig_run(void);
bool nconfig_pick_file(char *path);
bool nconfig_pick_in(const char *folder, char *path);
void nconfig_error(const char *error);

#endif
