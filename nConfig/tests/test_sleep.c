#include "../src/sleep.c"
#include "files.h"
#include "common/browser.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static char documents[] = "/tmp/nconfig-sleep-XXXXXX";
static unsigned idle, deep, errors;
static int row, draft;
static bool accept;

const char *get_documents_dir(void) { return documents; }
const char *ui_text(const char *en, const char *zh, const char *fr) {
    (void)zh; (void)fr;
    return en;
}
void nconfig_error(const char *error) { assert(error && *error); ++errors; }

int ui_menu(UiCanvas *canvas, const char *title, const char *const *items, unsigned count, unsigned selected) {
    (void)canvas; (void)title; (void)items; (void)count; (void)selected;
    int choice = row;
    row = -1;
    return choice;
}

bool ui_form(const char *title, UiField *fields, unsigned count) {
    (void)title;
    assert(count && fields[0].type == UI_FIELD_NUMBER);
    assert(draft >= fields[0].min && draft <= fields[0].max);
    *fields[0].value = draft;
    return accept;
}

static void apd(unsigned seconds, unsigned mode) {
    assert(mode == 0);
    idle = seconds;
}

static int alarm_add(unsigned id, unsigned seconds, unsigned repeat, unsigned mode) {
    assert(id == 2 && !repeat && !mode);
    deep = seconds;
    return 0;
}

static void restore_idle(unsigned choice) { assert(choice == 3); idle = 300; }
static void restore_deep(unsigned choice) { assert(choice == 2); deep = 172800; }

static void edit(int timer, int value, bool save) {
    row = timer;
    draft = value;
    accept = save;
    sleep_page(NULL);
}

static void cleanup(void) {
    char error[FILENAME_MAX + 160];
    assert(files_delete(documents, error, sizeof(error)));
}

int main(void) {
    assert(mkdtemp(documents) && !atexit(cleanup));
    const char *error;
    assert(sleep_init(&error) && !timers);
    static const uint8_t choices[] = {3, 2};
    static const Timers os = {0, apd, alarm_add, {restore_idle, restore_deep}, choices};
    timers = &os;
    edit(STANDBY, 1, true);
    assert(idle == 60 && !deep);
    edit(HIBERNATE, 120, true);
    assert(idle == 60 && deep == 432000);
    edit(STANDBY, 30, false);
    idle = deep = 0;
    assert(sleep_init(&error) && idle == 60 && deep == 432000);
    edit(HIBERNATE, 0, true);
    assert(idle == 60 && deep == 172800);
    edit(STANDBY, 0, true);
    assert(idle == 300 && deep == 172800 && !errors);
    idle = deep = 0;
    assert(sleep_init(&error) && !idle && !deep);

    unsigned invalid = 31;
    assert(settings_number("standby_minutes", &invalid, true, &error));
    edit(HIBERNATE, 1, true);
    deep = 0;
    assert(!sleep_init(&error) && error && !idle && deep == 3600);
    char tmp[FILENAME_MAX];
    assert(browser_join_path(tmp, sizeof(tmp), documents, "ndless/nkits/nconfig.cfg.nconfig.tmp"));
    FILE *file = fopen(tmp, "wb");
    assert(file && !fclose(file));
    edit(HIBERNATE, 12, true);
    assert(errors == 1 && deep == 3600);
    puts("nConfig sleep tests passed");
    return 0;
}
