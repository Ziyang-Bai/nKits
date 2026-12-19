#include "save_fixture.h"
#include <setjmp.h>

static jmp_buf finished;
static int program_status;
static bool owner_alive;
static bool power_owner;
static bool battery_owner;
static bool recent_owner;
static bool launcher_owner;
static bool install_documents, documents_owner;
static void leave_program(int status) __attribute__((noreturn));

#define main nconfig_main
#define _exit leave_program
#include "../src/main.c"
#undef _exit
#undef main

void enable_relative_paths(char **args) { (void)args; if (at_startup) assert(!chdir("/")); }
bool monitor_init(const char **error) { *error = NULL; return true; }
bool monitor_retained(void) { return false; }
bool autosave_init(const char **error) { *error = NULL; return true; }
bool autosave_retained(void) { return false; }
bool sleep_init(const char **error) { *error = NULL; return true; }
void wait_no_key_pressed(void) {}
UiLanguage ui_language_init(void) { return UI_ENGLISH; }
void nconfig_error(const char *error) { (void)error; assert(false); }

bool power_init(const char **error) {
    *error = NULL;
    if (power_owner) nl_set_resident();
    return true;
}

bool power_retained(void) { return power_owner; }

bool battery_init(const char **error) {
    *error = NULL;
    if (battery_owner) nl_set_resident();
    return true;
}

bool battery_retained(void) { return battery_owner; }

bool drag_init(const char **error) { *error = NULL; return true; }
bool recent_init(const char **error) {
    *error = NULL;
    if (recent_owner) nl_set_resident();
    return true;
}
bool recent_retained(void) { return recent_owner; }

bool launcher_init(const char **error) {
    *error = NULL;
    if (launcher_owner) nl_set_resident();
    return true;
}

bool launcher_retained(void) { return launcher_owner; }

bool documents_init(const char **error) {
    *error = NULL;
    documents_owner = install_documents;
    if (documents_owner) nl_set_resident();
    return true;
}

bool documents_retained(void) { return documents_owner; }

int nl_exec(const char *name, int argc, char **args) {
    (void)name; (void)argc; (void)args;
    /* r2023 ld_exec_with_args resets this global, including for nested calls. */
    program_resident = false;
    return 0;
}

bool ime_init(const char **error) {
    *error = NULL;
    return nl_exec("/documents/nedit-pinyin.tns", 0, NULL) == 0;
}

void ime_foreground(bool foreground) {
    (void)foreground;
    nl_exec("/documents/nedit-pinyin.tns", 0, NULL);
}

int nconfig_run(void) {
    assert(!at_startup);
    ime_foreground(true);
    return 0;
}

static void leave_program(int status) {
    program_status = status;
    longjmp(finished, 1);
}

static bool launch(bool from_startup) {
    bool fresh = !running;
    char *args[] = {"/documents/nconfig.tns", NULL};
    at_startup = from_startup;
    program_resident = retained = false;
    state = NULL;
    char before[FILENAME_MAX], after[FILENAME_MAX];
    assert(getcwd(before, sizeof(before)));
    if (!setjmp(finished)) program_status = nconfig_main(1, args);
    assert(getcwd(after, sizeof(after)) && !strcmp(before, after));
    assert(program_status == 0);
    if (fresh && running) owner_alive = program_resident;
    return program_resident;
}

static bool dispatch(void) {
    if (!owner_alive) return false;
    struct s_ns_event key = {.type = 8};
    event_callback(running, &key);
    assert(key.type == 8);
    return true;
}

static void test_touch_rate(void) {
    const char *error;
    uint32_t *touch = (void *)0x10110000;
    uint16_t *options = (void *)0x10111000;
    *(uint32_t *)0x1001eaa0 = *(uint32_t *)0x1001e820 = (uintptr_t)options;
    *(uint32_t *)0x1001ea68 = 0xe1dc00be;
    *(uint32_t *)0x1001d5c4 = (uintptr_t)touch;
    *(uint32_t *)0x1001d210 = 0xe594301c;
    *(uint32_t *)0x1001d5f4 = (uintptr_t)touch + 0x23c;
    touch[0x254 / 4] = 0x1001e408;
    touch[0x14 / 4] = 4;
    touch[0x18 / 4] = 11;
    options[7] = touch[0x1c / 4] = 6;
    reset(0x1042aee0, "");
    assert(!launch(false) && !touch_rate_enabled());
    assert(touch_rate_set_enabled(true, &error) && touch[0x1c / 4] == 3 && options[7] == 3);
    options[7] = touch[0x1c / 4] = 6;
    assert(!launch(true) && touch_rate_enabled() && touch[0x1c / 4] == 3 && options[7] == 3);
    assert(touch[0x14 / 4] == 4 && touch[0x18 / 4] == 11);

    char tmp[FILENAME_MAX];
    assert(browser_join_path(tmp, sizeof(tmp), preferences, "nconfig.cfg.nconfig.tmp"));
    FILE *file = fopen(tmp, "wb");
    assert(file && !fclose(file));
    assert(!touch_rate_set_enabled(false, &error) && error && touch_rate_enabled());
    assert(!remove(tmp));
    assert(touch_rate_set_enabled(false, &error) && touch[0x1c / 4] == 6 && options[7] == 6);
    assert(!launch(true) && !touch_rate_enabled());

    reset(0x10429ec0, "fast_touchpad=1\n");
    assert(!launch(true) && touch[0x1c / 4] == 3);
    options[7] = 6;
    assert(!touch_rate_set_enabled(false, &error) && error && touch[0x1c / 4] == 3);
    options[7] = touch[0x1c / 4] = 5;
    assert(!touch_rate_set_enabled(true, &error) && error && touch[0x1c / 4] == 5);
    options[7] = touch[0x1c / 4] = 6;
    touch[0x254 / 4] = 0;
    assert(!touch_rate_init(&error) && error && touch[0x1c / 4] == 6);
}

int main(void) {
    setup();
    test_touch_rate();
    reset(0x1042aee0u, "skip_save_confirmation=1\n");
    startup(save_entry());
    assert(launch(true));
    assert(dispatch() && owned(state));
    unsigned modified = 1;
    assert(skip(&modified) == 0x13f2u && !modified);

    /* Reopening must neither free the original owner nor retain the new UI. */
    assert(!launch(false));
    assert(dispatch() && owned(state));
    modified = 1;
    assert(skip(&modified) == 0x13f2u && !modified);

    reset(0x1042aee0u, "");
    startup(save_entry());
    assert(launch(true));
    assert(dispatch() && native_entry(save_entry(), 0));

    reset(0x1042aee0u, "");
    power_owner = true;
    assert(launch(true) && !running);

    power_owner = false;
    battery_owner = true;
    assert(launch(true) && !running);
    battery_owner = false;
    recent_owner = true;
    assert(launch(true) && !running);
    recent_owner = false;
    install_documents = true;
    assert(launch(true) && !running);
    install_documents = false;
    assert(!launch(false));
    launcher_owner = true;
    assert(launch(false) && !running);
    puts("nConfig nested Pinyin resident lifetime tests passed");
    return 0;
}
