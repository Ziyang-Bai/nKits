#include "save_fixture.h"
#include <setjmp.h>

static jmp_buf finished;
static int program_status;
static bool owner_alive;
static bool power_owner;
static bool launcher_owner;
static bool install_documents, documents_owner;
static void leave_program(int status) __attribute__((noreturn));

#define main nconfig_main
#define _exit leave_program
#include "../src/main.c"
#undef _exit
#undef main

void enable_relative_paths(char **args) { (void)args; }
void wait_no_key_pressed(void) {}
UiLanguage ui_language_init(void) { return UI_ENGLISH; }
void nconfig_error(const char *error) { (void)error; assert(false); }

bool power_init(const char **error) {
    *error = NULL;
    if (power_owner) nl_set_resident();
    return true;
}

bool power_retained(void) { return power_owner; }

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

int nconfig_run(const char *self) {
    (void)self;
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
    if (!setjmp(finished)) program_status = nconfig_main(1, args);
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

int main(void) {
    setup();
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
    install_documents = true;
    assert(launch(true) && !running);
    install_documents = false;
    assert(!launch(false));
    launcher_owner = true;
    assert(launch(false) && !running);
    puts("nConfig nested Pinyin resident lifetime tests passed");
    return 0;
}
