#include "app.h"
#include "resident.h"
#include "ui.h"
#include "language.h"
#include "common/browser.h"
#include "common/config_path.h"
#include "common/resident.h"
#include "name_ime.h"

#include <libndls.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct {
    App *app;
    Ui *ui;
    uint16_t polled, drawn;
} Frontend;

static void draw(Frontend *frontend) {
    App *app = frontend->app;
    if (!app->dirty) return;
    uint16_t now = msc_ticks();
    if (app->view == APP_JOB && !app->paused && !fileops_status(app->job)->cancel_requested &&
        (uint16_t)(frontend->drawn - now) < 3277) return;
    ui_draw(frontend->ui, app);
    app->dirty = false;
    frontend->drawn = now;
}

static bool pump(void *ctx) {
    Frontend *frontend = ctx;
    App *app = frontend->app;
    uint16_t now = msc_ticks();
    if ((uint16_t)(frontend->polled - now) < 328) return false;
    frontend->polled = now;
    ui_present(frontend->ui);
    InputEvent event = input_poll(INPUT_BROWSE);
    bool cancel = event.action == INPUT_BACK;
    if (app->job) {
        if (cancel) {
            app->paused = false;
            fileops_cancel(app->job);
            app->dirty = true;
        } else if (app->view == APP_JOB && event.action == INPUT_CHARACTER &&
                   event.character == ' ') app_handle(app, event);
        cancel = false;
    }
    if (cancel && app->scanning) {
        /* Finish the current BOT command before leaving a space scan. */
        app->cancel_scan = true;
        cancel = false;
    }
    if (storage_mutating()) cancel = false;
    draw(frontend);
    return cancel;
}

static void draw_ime(void *ctx, const ImeView *view) {
    Frontend *frontend = ctx;
    frontend->ui->composition = view;
    ui_draw(frontend->ui, frontend->app);
    frontend->ui->composition = NULL;
}

static void launch(App *app, const char *directory, const char *root) {
    static const char *const programs[] = {"nedit.tns", "nhex.tns", "nsee.tns", "nTexts.tns"};
    const char *name = programs[app->menu_selected];
    const char *folders[] = {directory, root, "/documents/nKits"};
    char program[FILENAME_MAX];
    char *args[] = {app->portal_path};
    for (unsigned i = 0; i < sizeof(folders) / sizeof(*folders); ++i) {
        if (!browser_join_path(program, sizeof(program), folders[i], name) ||
            access(program, F_OK)) continue;
        ResidentApi *api = resident_api();
        ResidentLoader execute = resident_document_loader();
        if (!execute) {
            app_return(app, "Cannot open file");
            return;
        }
        if (app->source.kind == STORAGE_USB) api->document_task = TCC_Current_Task_Pointer();
        int status = execute(program, 1, args);
        api->document_task = NULL;
        lcd_init(SCR_320x240_565);
        input_reset();
        app_return(app, status ? "Cannot open file" : NULL);
        return;
    }
    app_return(app, "Install the app beside nUSB or in Documents");
}

int main(int argc, char **argv) {
    Ui ui = {0};
    App *app;
    Frontend frontend;
    MscHooks hooks;
    const char *error;
    bool publisher = false;
    int result = 0;
    char settings[260], legacy[260];
    if (nl_isstartup()) {
        result = resident_init(&publisher) ? 1 : 0;
        if (publisher) _exit(result);
        return result;
    }

    const char *documents = config_documents(get_documents_dir());
    char directory[FILENAME_MAX];
    if (!browser_initial_directory(directory, sizeof(directory), argc ? argv[0] : NULL, documents))
        return 1;

    if (browser_join_path(legacy, sizeof(legacy), documents, "nusb.cfg") &&
        config_path(settings, sizeof(settings), documents, "nusb.cfg", legacy))
        language_init(settings);
    else language_init(NULL);
    if (!ui_init(&ui)) return 1;
    input_reset();
    bool missing_folder = access("/documents/USB", F_OK) != 0;
    error = resident_init(&publisher);
    app = error ? NULL : malloc(sizeof(*app));
    if (!error && !app) error = "Out of memory";
    if (error) {
        ui_draw_error(&ui, error);
        while (input_poll(INPUT_BROWSE).action != INPUT_BACK) msleep(10);
        result = 1;
    } else {
        resident_foreground(true);
        frontend = (Frontend){.app = app, .ui = &ui};
        hooks.pump = pump;
        hooks.ctx = &frontend;
        app_init(app, &hooks);
        if (publisher) strcpy(app->message, "Connect or reinsert an OTG drive");
        /* OS USB enumeration and completion callbacks run with IRQs enabled. */
        int intmask = TCT_Local_Control_Interrupts(0);
        while (app->running) {
            ui_present(&ui);
            app->now = resident_seconds();
            uint16_t start = msc_ticks();
            do {
                app_tick(app);
            } while (app->view == APP_JOB && !app->paused && (uint16_t)(start - msc_ticks()) < 328);
            frontend.polled = msc_ticks();
            InputEvent event = input_poll(app->view == APP_EDITOR ? INPUT_EDIT : INPUT_BROWSE);
            if (event.action == INPUT_IME_NEXT && app->view == APP_EDITOR && !app->editor.hex_mode) {
                ui_language_set((UiLanguage)language_current());
                name_ime_run(app, argc ? argv[0] : NULL, draw_ime, &frontend);
            } else app_handle(app, event);
            if (app->view == APP_LAUNCH) launch(app, directory, documents);
            draw(&frontend);
            if (app->view == APP_JOB && !app->paused) continue;
            unsigned elapsed = msc_wait();
            if (app->view != APP_DELETE_CONFIRM && app->view != APP_REPAIR && app->view != APP_CONFLICT)
                input_advance(elapsed);
        }
        app_destroy(app);
        TCT_Local_Control_Interrupts(intmask);
        free(app);
    }
    wait_no_key_pressed();
    ui_destroy(&ui);
    if (!error) resident_foreground(false);
    if (!result && ((publisher && missing_folder) || storage_changed())) {
        /* Refreshing the browser alone leaves its document list without focus. */
        int intmask = TCT_Local_Control_Interrupts(0);
        refresh_osscr();
        TCT_Local_Control_Interrupts(intmask);
    }
    if (publisher) {
        /* A nested nl_exec replaces Ndless's current resident flag. */
        nl_set_resident();
        _exit(result);
    }
    return result;
}
