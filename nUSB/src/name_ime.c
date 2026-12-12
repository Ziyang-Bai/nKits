#include "name_ime.h"
#include "common/browser.h"
#include "common/config_path.h"

#include <libndls.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    App *app;
    void (*draw)(void *context, const ImeView *view);
    void *context;
    bool composing;
    InputEvent pending;
} NameIme;

static InputEvent read_event(void *context) {
    NameIme *ime = context;
    App *app = ime->app;
    InputEvent event;
    /* nl_exec masks interrupts; USB completion and msc_wait need them enabled. */
    int mask = TCT_Local_Control_Interrupts(0);
    do {
        input_advance(msc_wait());
        app_tick(app);
        if (app->view != APP_EDITOR) {
            event = (InputEvent){INPUT_IME_NEXT, 0};
            break;
        }
        event = input_poll(ime->composing ? INPUT_COMPOSING : INPUT_EDIT);
    } while (event.action == INPUT_NONE);
    TCT_Local_Control_Interrupts(mask);
    if (ime->composing && event.action == INPUT_DELETE) event.action = INPUT_BACKSPACE;
    return event;
}

static bool commit(void *context, const char *text, size_t length) {
    NameIme *ime = context;
    return name_editor_commit(&ime->app->editor, text, length);
}

static bool forward(void *context, InputEvent event) {
    NameIme *ime = context;
    /* Close the module before accepting a name can start file I/O. */
    if (event.action == INPUT_ENTER || event.action == INPUT_BACK || event.action == INPUT_CATALOG) {
        ime->pending = event;
        return false;
    }
    name_editor_handle(&ime->app->editor, event);
    return true;
}

static void draw_view(void *context, const ImeView *view) {
    NameIme *ime = context;
    if (ime->app->view != APP_EDITOR) return;
    ime->composing = view->preedit[0] != '\0';
    ime->draw(ime->context, view);
}

void name_ime_run(App *app, const char *program,
                  void (*draw)(void *context, const ImeView *view), void *context) {
    char directory[FILENAME_MAX];
    NameIme ime = {.app = app, .draw = draw, .context = context};
    ImeHost host = {NEDIT_IME_ABI, sizeof(host), &ime, read_event, commit, forward, draw_view};
    app->editor.error[0] = '\0';
    if (!browser_initial_directory(directory, sizeof(directory), program,
                                   config_documents(get_documents_dir())) ||
        ime_run(directory, &host) < 0) {
        strcpy(app->editor.error, "Could not load nedit-pinyin.tns");
    } else if (ime.pending.action != INPUT_NONE) {
        app_handle(app, ime.pending);
    }
    app->dirty = true;
}
