#ifndef NUSB_APP_H
#define NUSB_APP_H

#include "browser.h"
#include "fileops.h"
#include "input.h"
#include "name_editor.h"
#include "trash.h"

typedef enum { APP_WAITING, APP_READING, APP_LIST, APP_ERROR } AppState;
typedef enum {
    APP_BROWSER, APP_MENU, APP_HELP, APP_ABOUT, APP_PICKER, APP_PICKER_MENU,
    APP_EDITOR, APP_DELETE_CONFIRM, APP_JOB, APP_CONFLICT, APP_RESULT, APP_DETAILS,
    APP_LANGUAGE, APP_HOME, APP_SORT, APP_SPACE, APP_TRASH, APP_TRASHING,
    APP_OPEN_WITH, APP_LAUNCH, APP_PREVIEW, APP_REPAIR
} AppView;
typedef enum { EDIT_RENAME, EDIT_FOLDER, EDIT_CONFLICT, EDIT_SEARCH } AppEdit;
typedef enum {
    MENU_COPY, MENU_MOVE, MENU_RENAME, MENU_DELETE, MENU_FOLDER, MENU_SEARCH,
    MENU_SORT, MENU_SELECT_ALL, MENU_INVERT, MENU_TRASH, MENU_UNDO,
    MENU_SPACE, MENU_CHECK, MENU_EJECT, MENU_STORAGE, MENU_REFRESH, MENU_HELP, MENU_ABOUT,
    MENU_LANGUAGE, MENU_EXIT, MENU_COUNT
} AppMenu;

enum { OPEN_EDIT, OPEN_HEX, OPEN_SEE, OPEN_TEXTS, OPEN_PREVIEW, OPEN_COUNT };
enum { PREVIEW_COLUMNS = 8, PREVIEW_SIZE = PREVIEW_COLUMNS * BROWSER_ROWS };

typedef struct {
    Browser browser;
    BlockDevice disk;
    MscInfo info;
    MscHooks hooks;
    MscResult last_msc;
    AppState state;
    AppView view;
    unsigned menu_selected;
    unsigned home_selected;
    AppView information_parent;
    unsigned information_page;
    int language_status;
    bool session;
    uint32_t acquired_session_id, acquired_generation;
    bool running;
    bool dirty;
    char message[128];
    FileJob *job;
    bool job_media_failed;
    FileOperation operation;
    StorageLocation source, source_parent;
    unsigned source_selected;
    uint32_t source_page;
    NameEditor editor;
    AppEdit edit;
    unsigned detail_scroll;
    StorageLimits detail_limits;
    char portal_path[260];
    FsResult portal_result;
    BrowserMarks batch;
    size_t batch_index;
    char source_filter[768];
    bool paused;
    uint32_t now, started;
    uint64_t bytes_at_start;
    uint64_t total, available;
    bool scanning, cancel_scan;
    TrashList trash;
    size_t trash_index;
    bool purge;
    unsigned char preview[PREVIEW_SIZE];
    uint32_t preview_count;
    uint64_t preview_offset;
} App;

void app_init(App *app, const MscHooks *hooks);
void app_destroy(App *app);
void app_tick(App *app);
void app_handle(App *app, InputEvent event);
void app_refresh(App *app);
const char *app_result_message(FsResult result);
unsigned app_conflicts(const FileJobStatus *status, FileDecision *decisions);
void app_return(App *app, const char *error);

#endif
