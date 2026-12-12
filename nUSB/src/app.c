#include "app.h"
#include "resident.h"
#include "language.h"
#include "common/information.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>

static void set_message(App *app, const char *text) {
    snprintf(app->message, sizeof(app->message), "%s", text);
    app->dirty = true;
}

const char *app_result_message(FsResult result) {
    switch (result) {
    case FS_OK: return "Completed";
    case FS_NO_DEVICE: return "Drive disconnected - refresh to reconnect";
    case FS_UNSUPPORTED: return "Unsupported filesystem";
    case FS_CANCELLED: return "Cancelled; completed items kept";
    case FS_PATH_TOO_LONG: return "Path too long";
    case FS_NOT_FOUND: return "Directory or file not found";
    case FS_NO_MEMORY: return "Out of memory";
    case FS_WRITE_PROTECTED: return "Read-only storage or file";
    case FS_NO_SPACE: return "Storage full";
    case FS_EXISTS: return "Destination already exists";
    case FS_DENIED: return "Operation denied";
    case FS_INVALID_ARGUMENT: return "Invalid name or destination";
    case FS_BUSY: return "Close USB documents and retry";
    case FS_TOO_LARGE: return "File exceeds destination size limit";
    default: return "Filesystem I/O error";
    }
}

static const char *msc_message(MscResult result) {
    switch (result) {
    case MSC_NO_DEVICE: return "Connect an OTG drive";
    case MSC_UNSUPPORTED: return "Unsupported USB device";
    case MSC_TIMEOUT: return "USB timeout";
    case MSC_PROTOCOL_ERROR: return "USB protocol error";
    case MSC_CANCELLED: return "Cancelled - Ctrl+R to refresh";
    case MSC_BUSY: return "Close USB documents and retry";
    case MSC_STALLED: return "USB endpoint stalled";
    case MSC_COMMAND_FAILED: return "USB command failed";
    case MSC_WRITE_PROTECTED: return "USB drive is write-protected";
    default: return "USB I/O error";
    }
}

static bool owns_session(const App *app) {
    ResidentApi *api = resident_api();
    return app->session && api && api->session_active &&
           api->session_id == app->acquired_session_id;
}

static void close_session(App *app) {
    if (owns_session(app)) {
        fs_unmount();
        msc_close();
    }
    app->session = false;
}

static void disconnected(App *app) {
    close_session(app);
    browser_clear(&app->browser);
    app->state = APP_WAITING;
    set_message(app, "Connect an OTG drive; Menu: Storage");
}

static void fs_result(App *app, FsResult result) {
    if (result == FS_OK) {
        app->state = APP_LIST;
        set_message(app, app->browser.count ? "" : "Empty directory");
    } else if (result == FS_NO_DEVICE && app->browser.kind == STORAGE_USB) {
        disconnected(app);
    } else {
        app->state = APP_ERROR;
        set_message(app, app->last_msc != MSC_OK ? msc_message(app->last_msc) :
                    app_result_message(result));
    }
}

static uint32_t disk_generation(void *ctx) {
    App *app = ctx;
    MscInfo info;
    msc_poll(&info);
    return owns_session(app) ? info.generation : ~app->acquired_generation;
}

static MscResult disk_read(void *ctx, uint32_t lba, uint32_t count, void *buf) {
    App *app = ctx;
    app->last_msc = owns_session(app) ? msc_read(lba, count, buf) : MSC_NO_DEVICE;
    if (app->last_msc == MSC_OK && app->cancel_scan) return MSC_CANCELLED;
    return app->last_msc;
}

static MscResult disk_write(void *ctx, uint32_t lba, uint32_t count, const void *buf) {
    App *app = ctx;
    app->last_msc = owns_session(app) ? msc_write(lba, count, buf) : MSC_NO_DEVICE;
    return app->last_msc;
}

static MscResult disk_sync(void *ctx) {
    App *app = ctx;
    app->last_msc = owns_session(app) ? msc_sync() : MSC_NO_DEVICE;
    return app->last_msc;
}

static uint32_t disk_fattime(void *ctx) {
    ResidentApi *api = resident_api();
    (void)ctx;
    return api && api->fattime ? api->fattime() : 0;
}

static FsResult acquire(App *app) {
    MscResult result;
    FsResult fs;
    if (owns_session(app) && disk_generation(app) == app->acquired_generation) return FS_OK;
    close_session(app);
    result = msc_open(&app->info, &app->hooks);
    app->last_msc = result;
    if (result != MSC_OK) return result == MSC_BUSY ? FS_BUSY :
        result == MSC_NO_DEVICE ? FS_NO_DEVICE : result == MSC_CANCELLED ? FS_CANCELLED : FS_IO_ERROR;
    app->session = true;
    app->acquired_session_id = resident_api()->session_id;
    app->acquired_generation = app->info.generation;
    app->disk.ctx = app;
    app->disk.read = disk_read;
    app->disk.write = disk_write;
    app->disk.sync = disk_sync;
    app->disk.fattime = disk_fattime;
    app->disk.generation = disk_generation;
    app->disk.sector_size = app->info.sector_size;
    app->disk.sector_count = app->info.sector_count;
    fs = fs_mount(&app->disk);
    if (fs != FS_OK) close_session(app);
    return fs;
}

void app_init(App *app, const MscHooks *hooks) {
    memset(app, 0, sizeof(*app));
    browser_init(&app->browser);
    if (hooks) app->hooks = *hooks;
    app->running = true;
    app->state = APP_WAITING;
    app->view = APP_HOME;
    set_message(app, "Connect an OTG drive; Menu: Storage");
}

void app_destroy(App *app) {
    if (app->job) fileops_destroy(app->job);
    app->job = NULL;
    name_editor_destroy(&app->editor);
    browser_clear(&app->browser);
    browser_marks_clear(&app->batch);
    trash_free(&app->trash);
    close_session(app);
    memset(&app->hooks, 0, sizeof(app->hooks));
    app->running = false;
}

void app_refresh(App *app) {
    FsResult result = FS_OK;
    if (app->job) return;
    browser_clear(&app->browser);
    app->last_msc = MSC_OK;
    app->state = APP_READING;
    set_message(app, "Reading directory...");
    if (app->browser.kind == STORAGE_USB) {
        close_session(app);
        result = acquire(app);
    }
    if (result == FS_OK) result = browser_load(&app->browser, 0);
    fs_result(app, result);
    if (result != FS_OK && app->browser.kind == STORAGE_USB &&
        app->last_msc == MSC_OK && !app->session && fs_mount_error())
        set_message(app, fs_mount_error());
    if (result == FS_OK && app->browser.kind == STORAGE_USB) {
        FsVolumeInfo volume;
        if (fs_volume_info(&volume) == FS_OK && (volume.dirty || volume.media_failure))
            set_message(app, "Read-only exFAT: check volume on a computer");
    }
}

static void switch_storage(App *app) {
    StorageKind kind = app->browser.kind == STORAGE_USB ? STORAGE_INTERNAL : STORAGE_USB;
    if (app->view != APP_PICKER && app->view != APP_PICKER_MENU) close_session(app);
    browser_storage(&app->browser, kind);
    app_refresh(app);
}

static void restore_source(App *app) {
    FsResult result;
    browser_marks_clear(&app->batch);
    browser_clear(&app->browser);
    app->browser.kind = app->source_parent.kind;
    strcpy(app->browser.filter, app->source_filter);
    strcpy(app->browser.path, app->source_parent.path);
    app->browser.directories_only = false;
    app->view = APP_BROWSER;
    app->last_msc = MSC_OK;
    if (app->browser.kind == STORAGE_INTERNAL) close_session(app);
    result = app->browser.kind == STORAGE_USB ? acquire(app) : FS_OK;
    while (result == FS_OK) {
        result = browser_load(&app->browser, app->source_page);
        if (result == FS_OK && !app->browser.count && app->source_page) {
            app->source_page = 0;
            continue;
        }
        if (result != FS_NOT_FOUND || browser_is_root(&app->browser)) break;
        StorageLocation parent;
        browser_location(&app->browser, &parent);
        storage_parent(&parent);
        strcpy(app->browser.path, parent.path);
        app->source_page = 0;
        result = FS_OK;
    }
    if (app->browser.count) app->browser.selected = app->source_selected < app->browser.count ?
        app->source_selected : app->browser.count - 1;
    fs_result(app, result);
}

static FsResult begin_job(App *app, const StorageLocation *destination) {
    FsResult result = fileops_begin(&app->job, app->operation, &app->source, destination);
    if (result != FS_OK) {
        set_message(app, app_result_message(result));
        return result;
    }
    app->view = APP_JOB;
    app->job_media_failed = false;
    app->paused = false;
    app->started = app->now;
    app->bytes_at_start = 0;
    app->menu_selected = 0;
    app->detail_scroll = 0;
    app->dirty = true;
    return FS_OK;
}

static FsResult batch_source(App *app) {
    if (!app->batch.count) return FS_OK;
    return storage_join(&app->source, &app->source_parent, app->batch.names[app->batch_index]);
}

static FsResult start_item(App *app) {
    StorageLocation parent, destination;
    FsResult result = batch_source(app);
    if (result != FS_OK) return result;
    if (app->operation == FILE_DELETE) return begin_job(app, NULL);
    browser_location(&app->browser, &parent);
    result = storage_join(&destination, &parent, strrchr(app->source.path, '/') + 1);
    return result == FS_OK ? begin_job(app, &destination) : result;
}

static void back_to_files(App *app, FsResult result) {
    trash_free(&app->trash);
    app->purge = false;
    restore_source(app);
    if (result != FS_OK) set_message(app, app_result_message(result));
}

static void finish_item(App *app, const FileJobStatus *status) {
    if (app->view == APP_RESULT) return;
    if (app->view == APP_EDITOR) name_editor_destroy(&app->editor);
    app->paused = false;
    if (status->result == FS_OK && !status->cancel_requested &&
        app->batch_index + 1 < app->batch.count) {
        ++app->batch_index;
        fileops_destroy(app->job);
        app->job = NULL;
        FsResult result = start_item(app);
        if (result != FS_OK) back_to_files(app, result);
    } else {
        app->view = APP_RESULT;
        app->dirty = true;
    }
}

unsigned app_conflicts(const FileJobStatus *status, FileDecision *decisions) {
    unsigned count = 0;
    decisions[count++] = FILE_SKIP;
    decisions[count++] = FILE_RENAME_ITEM;
    if (status->can_restore) decisions[count++] = FILE_RESTORE_BACKUP;
    if (status->can_resume) decisions[count++] = FILE_RESUME;
    if (status->can_overwrite) decisions[count++] = FILE_OVERWRITE;
    decisions[count++] = FILE_CANCEL;
    return count;
}

void app_tick(App *app) {
    MscInfo info;
    bool changed;
    msc_poll(&info);
    changed = info.generation != app->info.generation;
    if (app->job) {
        const FileJobStatus *status = fileops_status(app->job);
        uint64_t bytes = status->bytes_done, copied = status->copied;
        uint64_t skipped = status->skipped, deleted = status->deleted;
        uint64_t total = status->items_total, bytes_total = status->bytes_total;
        int phase = status->phase;
        bool usb = app->source.kind == STORAGE_USB ||
            (app->operation != FILE_DELETE && status->destination.kind == STORAGE_USB);
        if (status->phase != FILE_RESULT && usb && !app->job_media_failed &&
            (!info.connected || info.generation != app->acquired_generation || !owns_session(app))) {
            app->job_media_failed = true;
            app->paused = false;
            fileops_fail(app->job, FS_NO_DEVICE);
            if (app->view == APP_EDITOR) name_editor_destroy(&app->editor);
            app->view = APP_JOB;
            app->dirty = true;
        }
        if (app->view != APP_EDITOR && !app->paused) fileops_step(app->job);
        status = fileops_status(app->job);
        if (status->phase == FILE_COPYING && phase != FILE_COPYING) {
            app->started = app->now;
            app->bytes_at_start = status->bytes_done;
        }
        if (phase != (int)status->phase || bytes != status->bytes_done || copied != status->copied ||
            skipped != status->skipped || deleted != status->deleted || total != status->items_total ||
            bytes_total != status->bytes_total) app->dirty = true;
        if (status->phase == FILE_RESULT) {
            finish_item(app, status);
        } else if (status->phase == FILE_CONFLICT && app->view != APP_EDITOR) {
            if (app->view != APP_CONFLICT) app->menu_selected = 0;
            app->view = APP_CONFLICT;
        }
        app->info = info;
        return;
    }
    if (changed || info.connected != app->info.connected) {
        bool picking = app->browser.directories_only;
        if (app->browser.kind == STORAGE_USB || (picking && app->source_parent.kind == STORAGE_USB)) {
            if (app->view == APP_EDITOR) name_editor_destroy(&app->editor);
            if (app->view != APP_HOME && app->view != APP_MENU && app->view != APP_HELP &&
                app->view != APP_ABOUT && app->view != APP_LANGUAGE) app->view = APP_BROWSER;
            trash_free(&app->trash);
            browser_marks_clear(&app->batch);
            app->purge = false;
            close_session(app);
            app->info = info;
            if (picking && app->source_parent.kind == STORAGE_INTERNAL) restore_source(app);
            else {
                browser_storage(&app->browser, STORAGE_USB);
                app->browser.directories_only = false;
                if (info.connected) app_refresh(app);
                else disconnected(app);
            }
            return;
        }
    }
    app->info = info;
    if (app->view == APP_TRASHING) {
        FsResult result = batch_source(app);
        if (result == FS_OK) result = trash_put(&app->source);
        if (result != FS_OK || ++app->batch_index >= app->batch.count)
            back_to_files(app, result);
        app->dirty = true;
    }
}

static void remember_parent(App *app) {
    browser_location(&app->browser, &app->source_parent);
    app->source_page = app->browser.page;
    app->source_selected = app->browser.selected;
    strcpy(app->source_filter, app->browser.filter);
    app->batch_index = 0;
}

static bool remember_source(App *app) {
    FsResult result = browser_selection(&app->browser, &app->source);
    if (result != FS_OK) {
        set_message(app, "Select a file or directory first");
        return false;
    }
    remember_parent(app);
    return true;
}

static void edit_name(App *app, AppEdit edit, const char *name) {
    name_editor_destroy(&app->editor);
    if (!name_editor_init(&app->editor, name)) {
        set_message(app, "Cannot edit name (memory or encoding)");
        return;
    }
    app->edit = edit;
    app->view = APP_EDITOR;
}

static void editor_event(App *app, InputEvent event) {
    NameEditResult result = app->edit == EDIT_SEARCH && event.action == INPUT_ENTER &&
        !app->editor.hex_mode ? NAME_ACCEPTED : name_editor_handle(&app->editor, event);
    AppView parent_view = app->browser.directories_only ? APP_PICKER : APP_BROWSER;
    FsResult fs = FS_OK;
    StorageLocation parent, target;
    if (result == NAME_EDITING) return;
    if (result == NAME_CANCELLED) {
        name_editor_destroy(&app->editor);
        app->view = app->edit == EDIT_CONFLICT ? APP_CONFLICT : parent_view;
        return;
    }
    if (app->edit == EDIT_SEARCH) {
        fs = browser_search(&app->browser, app->editor.text);
        if (fs == FS_OK) {
            app->view = APP_BROWSER;
            fs_result(app, fs);
        }
    } else if (app->edit == EDIT_CONFLICT) {
        fs = fileops_decide(app->job, FILE_RENAME_ITEM, app->editor.text);
        if (fs == FS_OK) app->view = APP_JOB;
    } else {
        if (app->edit == EDIT_FOLDER) browser_location(&app->browser, &parent);
        else parent = app->source_parent;
        fs = storage_join(&target, &parent, app->editor.text);
        if (fs == FS_OK && app->edit == EDIT_FOLDER) fs = storage_mkdir(&target);
        if (fs == FS_OK && app->edit == EDIT_RENAME) {
            if (!strcmp(target.path, app->source.path)) app->view = APP_BROWSER;
            else fs = begin_job(app, &target);
        } else if (fs == FS_OK) {
            app->view = parent_view;
            fs_result(app, browser_load(&app->browser, 0));
        }
    }
    if (fs != FS_OK) {
        snprintf(app->editor.error, sizeof(app->editor.error), "%s", app_result_message(fs));
    } else if (app->view != APP_EDITOR) name_editor_destroy(&app->editor);
}

static void details(App *app) {
    StorageLocation location;
    FsEntry parent;
    ResidentApi *api = resident_api();
    if (!app->browser.count) return;
    browser_location(&app->browser, &location);
    memset(&app->detail_limits, 0, sizeof(app->detail_limits));
    storage_limits(&location, &app->detail_limits);
    app->portal_path[0] = '\0';
    app->portal_result = FS_UNSUPPORTED;
    if (location.kind == STORAGE_USB && api && api->portal_path &&
        storage_stat(&location, &parent) == FS_OK)
        app->portal_result = api->portal_path(&app->browser.entries[app->browser.selected],
            &parent.identity, app->portal_path, sizeof(app->portal_path));
    app->detail_scroll = 0;
    app->view = APP_DETAILS;
    app->dirty = true;
}

static void preview(App *app, uint64_t offset) {
    StorageFile *file;
    FsResult result = storage_open(&app->source, FS_OPEN_READ, &file);
    if (result == FS_OK) {
        result = storage_seek(file, offset);
        if (result == FS_OK)
            result = storage_read(file, app->preview, PREVIEW_SIZE, &app->preview_count);
        FsResult closed = storage_close(file);
        if (result == FS_OK) result = closed;
    }
    if (result == FS_OK) {
        app->view = APP_PREVIEW;
        app->preview_offset = offset;
        app->dirty = true;
    } else {
        app->view = APP_BROWSER;
        set_message(app, app_result_message(result));
    }
}

static void open_with(App *app) {
    const FsEntry *entry = &app->browser.entries[app->browser.selected];
    if (!remember_source(app)) return;
    if (entry->size > INT32_MAX) {
        preview(app, 0);
        return;
    }
    const char *name = entry->name;
    size_t length = strlen(name);
    if (length >= 4 && !strcasecmp(name + length - 4, ".tns")) length -= 4;
    const char *ext = name + length;
    while (ext > name && ext[-1] != '.') --ext;
    size_t n = name + length - ext;
    app->menu_selected = OPEN_HEX;
    if (n == 3 && !strncasecmp(ext, "txt", n)) app->menu_selected = OPEN_TEXTS;
    else if ((n == 3 && (!strncasecmp(ext, "png", n) || !strncasecmp(ext, "jpg", n) ||
                          !strncasecmp(ext, "bmp", n))) ||
             (n == 4 && !strncasecmp(ext, "jpeg", n))) app->menu_selected = OPEN_SEE;
    else if ((n == 2 && !strncasecmp(ext, "md", n)) ||
             (n == 3 && (!strncasecmp(ext, "cfg", n) || !strncasecmp(ext, "lua", n))))
        app->menu_selected = OPEN_EDIT;
    app->view = APP_OPEN_WITH;
}

static void launch_file(App *app) {
    if (app->menu_selected == OPEN_PREVIEW) {
        preview(app, 0);
        return;
    }
    if (app->source.kind == STORAGE_USB) {
        details(app);
        if (app->portal_result != FS_OK) {
            app->view = APP_BROWSER;
            set_message(app, app_result_message(app->portal_result));
            return;
        }
        char *path = app->portal_path;
        if (path[1] == ':') memmove(path, path + 2, strlen(path + 2) + 1);
        for (; *path; ++path) if (*path == '\\') *path = '/';
        close_session(app);
    } else {
        if (strlen(app->source.path) >= sizeof(app->portal_path)) {
            app->view = APP_BROWSER;
            set_message(app, app_result_message(FS_PATH_TOO_LONG));
            return;
        }
        strcpy(app->portal_path, app->source.path);
    }
    app->view = APP_LAUNCH;
}

void app_return(App *app, const char *error) {
    restore_source(app);
    if (error) set_message(app, error);
}

static void menu_action(App *app) {
    Browser *browser = &app->browser;
    FsResult result = FS_OK;
    app->view = APP_BROWSER;
    if (app->menu_selected < MENU_EJECT && app->state != APP_LIST) return;
    switch (app->menu_selected) {
    case MENU_COPY: case MENU_MOVE: case MENU_DELETE:
        if (!remember_source(app)) break;
        app->batch = browser->marks;
        browser->marks = (BrowserMarks){0};
        if (app->menu_selected == MENU_DELETE) {
            app->operation = FILE_DELETE;
            app->menu_selected = 0;
            app->view = APP_DELETE_CONFIRM;
        } else {
            app->operation = app->menu_selected == MENU_COPY ? FILE_COPY : FILE_MOVE;
            browser->filter[0] = 0;
            browser->directories_only = true;
            app->view = APP_PICKER;
            fs_result(app, browser_load(browser, 0));
        }
        break;
    case MENU_RENAME:
        if (!remember_source(app)) break;
        app->operation = FILE_RENAME;
        edit_name(app, EDIT_RENAME, browser->entries[browser->selected].name);
        break;
    case MENU_FOLDER: edit_name(app, EDIT_FOLDER, ""); break;
    case MENU_SEARCH: edit_name(app, EDIT_SEARCH, browser->filter); break;
    case MENU_SORT:
        app->view = APP_SORT;
        app->menu_selected = browser->sort;
        break;
    case MENU_SELECT_ALL: case MENU_INVERT:
        result = browser_select_all(browser, app->menu_selected == MENU_INVERT);
        break;
    case MENU_TRASH: case MENU_UNDO:
        remember_parent(app);
        result = trash_list(browser->kind, &app->trash);
        if (result != FS_OK) break;
        if (!app->trash.count) {
            trash_free(&app->trash);
            set_message(app, "Trash is empty");
        } else if (app->menu_selected == MENU_UNDO) {
            result = trash_restore(browser->kind, &app->trash.items[0]);
            back_to_files(app, result);
        } else {
            app->trash_index = 0;
            app->view = APP_TRASH;
        }
        break;
    case MENU_SPACE: case MENU_CHECK:
        app->scanning = true;
        set_message(app, "Scanning");
        if (app->menu_selected == MENU_SPACE) {
            browser_location(browser, &app->source_parent);
            result = storage_space(&app->source_parent, &app->total, &app->available);
            if (result == FS_OK) app->view = APP_SPACE;
            set_message(app, "");
        } else if (browser->kind == STORAGE_USB) {
            bool stale;
            result = fs_check_usage(&stale, NULL);
            if (result == FS_OK && stale) {
                app->view = APP_REPAIR;
                app->menu_selected = 0;
                set_message(app, "");
            } else if (result == FS_OK) set_message(app, "Space accounting checked");
        } else set_message(app, "Select USB storage first");
        app->scanning = app->cancel_scan = false;
        break;
    case MENU_EJECT: {
        close_session(app);
        MscResult ejected = msc_eject();
        msc_poll(&app->info);
        if (browser->kind == STORAGE_USB) {
            if (ejected == MSC_OK) disconnected(app);
            else app_refresh(app);
        }
        set_message(app, ejected == MSC_OK ? "Safe to remove USB drive" : msc_message(ejected));
        break;
    }
    case MENU_STORAGE: switch_storage(app); break;
    case MENU_REFRESH: app_refresh(app); break;
    case MENU_HELP: case MENU_ABOUT:
        app->information_page = app->menu_selected == MENU_HELP ? 0 :
            (LANGUAGE_HELP_COUNT + UI_INFORMATION_ROWS - 1) / UI_INFORMATION_ROWS;
        app->information_parent = APP_MENU;
        app->view = app->menu_selected == MENU_HELP ? APP_HELP : APP_ABOUT;
        break;
    case MENU_LANGUAGE:
        app->information_parent = APP_MENU;
        app->view = APP_LANGUAGE;
        app->menu_selected = language_current();
        app->language_status = 0;
        break;
    case MENU_EXIT: app->running = false; break;
    }
    app->dirty = true;
    if (result != FS_OK) set_message(app, app_result_message(result));
}

void app_handle(App *app, InputEvent event) {
    InputAction action = event.action;
    FsResult result = FS_OK;
    if (action == INPUT_NONE) return;
    app->dirty = true;
    if (app->view == APP_EDITOR) { editor_event(app, event); return; }
    if (app->view == APP_HOME) {
        if (action == INPUT_BACK) app->running = false;
        else if (action == INPUT_UP && app->home_selected) --app->home_selected;
        else if (action == INPUT_DOWN && app->home_selected < 5) ++app->home_selected;
        else if (action == INPUT_ENTER) {
            if (app->home_selected < 2) {
                StorageKind kind = app->home_selected ? STORAGE_INTERNAL : STORAGE_USB;
                app->view = APP_BROWSER;
                if (app->browser.kind != kind) {
                    close_session(app);
                    browser_storage(&app->browser, kind);
                    app_refresh(app);
                }
            } else if (app->home_selected < 4) {
                app->information_page = app->home_selected == 2 ? 0 :
                    (LANGUAGE_HELP_COUNT + UI_INFORMATION_ROWS - 1) / UI_INFORMATION_ROWS;
                app->information_parent = APP_HOME;
                app->view = app->home_selected == 2 ? APP_HELP : APP_ABOUT;
            } else if (app->home_selected == 4) {
                app->information_parent = APP_HOME;
                app->view = APP_LANGUAGE;
                app->menu_selected = language_current();
                app->language_status = 0;
            } else app->running = false;
        }
        return;
    }
    if (app->view == APP_LANGUAGE) {
        if (action == INPUT_BACK || action == INPUT_MENU) {
            app->view = app->information_parent;
            app->menu_selected = MENU_LANGUAGE;
        } else if (action == INPUT_UP && app->menu_selected) --app->menu_selected;
        else if (action == INPUT_DOWN && app->menu_selected + 1 < LANGUAGE_COUNT)
            ++app->menu_selected;
        else if (action == INPUT_ENTER)
            app->language_status = language_select((Language)app->menu_selected) ? 1 : -1;
        return;
    }
    if (app->view == APP_RESULT) {
        if (action == INPUT_UP && app->detail_scroll) --app->detail_scroll;
        else if (action == INPUT_DOWN && app->detail_scroll < 1024) ++app->detail_scroll;
        else if (action == INPUT_ENTER || action == INPUT_BACK) {
            result = fileops_status(app->job)->result;
            app->view = APP_BROWSER;
            fileops_destroy(app->job);
            app->job = NULL;
            if (app->purge && result == FS_OK)
                result = trash_forget(app->browser.kind, &app->trash.items[app->trash_index]);
            back_to_files(app, result);
        }
        return;
    }
    if (app->view == APP_JOB || app->view == APP_CONFLICT) {
        const FileJobStatus *status = fileops_status(app->job);
        if (action == INPUT_BACK) {
            app->paused = false;
            fileops_cancel(app->job);
            app->view = APP_JOB;
        } else if (app->view == APP_CONFLICT) {
            FileDecision decisions[6];
            unsigned count = app_conflicts(status, decisions);
            if (action == INPUT_UP && app->menu_selected) --app->menu_selected;
            else if (action == INPUT_DOWN && app->menu_selected + 1 < count) ++app->menu_selected;
            else if (action == INPUT_ENTER) {
                FileDecision choice = decisions[app->menu_selected];
                if (choice == FILE_RENAME_ITEM) {
                    const char *path = status->destination.path;
                    const char *name = strrchr(path, '/');
                    edit_name(app, EDIT_CONFLICT, name ? name + 1 : path);
                } else {
                    result = fileops_decide(app->job, choice, NULL);
                    if (result != FS_OK) fileops_fail(app->job, result);
                    app->view = APP_JOB;
                }
            }
        } else if (action == INPUT_CHARACTER && event.character == ' ' &&
                   !status->cancel_requested && !app->job_media_failed) {
            app->paused = !app->paused;
            app->started = app->now;
            app->bytes_at_start = status->bytes_done;
        }
        return;
    }
    if (app->view == APP_HELP || app->view == APP_ABOUT) {
        if (action == INPUT_BACK || action == INPUT_ENTER || action == INPUT_MENU)
            app->view = app->information_parent;
        else if (action == INPUT_LEFT)
            app->information_page = (app->information_page + ui_information_pages(LANGUAGE_HELP_COUNT) - 1) %
                ui_information_pages(LANGUAGE_HELP_COUNT);
        else if (action == INPUT_RIGHT || action == INPUT_TAB)
            app->information_page = (app->information_page + 1) % ui_information_pages(LANGUAGE_HELP_COUNT);
        return;
    }
    if (app->view == APP_DETAILS) {
        if (action == INPUT_BACK || action == INPUT_ENTER || action == INPUT_MENU)
            app->view = APP_BROWSER;
        else if (action == INPUT_UP && app->detail_scroll) --app->detail_scroll;
        else if (action == INPUT_DOWN && app->detail_scroll < 1024) ++app->detail_scroll;
        return;
    }
    if (app->view == APP_TRASHING) {
        if (action == INPUT_BACK) back_to_files(app, FS_CANCELLED);
        return;
    }
    if (app->view == APP_TRASH) {
        TrashItem *item = &app->trash.items[app->trash_index];
        if (action == INPUT_BACK) {
            trash_free(&app->trash);
            app->view = APP_BROWSER;
        } else if (action == INPUT_UP && app->trash_index) --app->trash_index;
        else if (action == INPUT_DOWN && app->trash_index + 1 < app->trash.count) ++app->trash_index;
        else if (action == INPUT_ENTER)
            back_to_files(app, trash_restore(app->browser.kind, item));
        else if (action == INPUT_DELETE) {
            result = trash_payload(app->browser.kind, item, &app->source);
            if (result != FS_OK) back_to_files(app, result);
            else {
                app->purge = true;
                app->operation = FILE_DELETE;
                app->view = APP_DELETE_CONFIRM;
                app->menu_selected = 0;
            }
        }
        return;
    }
    if (app->view == APP_REPAIR) {
        if (action == INPUT_UP) app->menu_selected = 0;
        else if (action == INPUT_DOWN) app->menu_selected = 1;
        else if (action == INPUT_BACK || action == INPUT_ENTER) {
            app->view = APP_BROWSER;
            if (action == INPUT_ENTER && app->menu_selected) {
                set_message(app, "Scanning");
                set_message(app, app_result_message(storage_repair_usage()));
            }
        }
        return;
    }
    if (app->view == APP_DELETE_CONFIRM) {
        if (action == INPUT_UP && app->menu_selected) --app->menu_selected;
        else if (action == INPUT_DOWN && app->menu_selected < (app->purge ? 1u : 2u)) ++app->menu_selected;
        else if (action == INPUT_BACK || (action == INPUT_ENTER && !app->menu_selected)) {
            if (!app->purge) {
                app->browser.marks = app->batch;
                app->batch = (BrowserMarks){0};
            }
            app->view = app->purge ? APP_TRASH : APP_BROWSER;
            app->purge = false;
        } else if (action == INPUT_ENTER) {
            if (!app->purge && app->menu_selected == 1) app->view = APP_TRASHING;
            else if ((result = start_item(app)) != FS_OK) back_to_files(app, result);
        }
        return;
    }
    if (app->view == APP_PREVIEW) {
        uint64_t offset = app->preview_offset;
        uint64_t size = app->browser.entries[app->browser.selected].size;
        uint64_t last = size ? (size - 1) / PREVIEW_SIZE * PREVIEW_SIZE : 0;
        if (action == INPUT_BACK || action == INPUT_ENTER) app->view = APP_BROWSER;
        else if (action == INPUT_HOME) offset = 0;
        else if (action == INPUT_END) offset = last;
        else if (action == INPUT_UP || action == INPUT_LEFT || action == INPUT_PAGE_UP) {
            uint64_t step = action == INPUT_PAGE_UP ? PREVIEW_SIZE * 16384 : PREVIEW_SIZE;
            offset = offset < step ? 0 : offset - step;
        } else if (action == INPUT_DOWN || action == INPUT_RIGHT || action == INPUT_PAGE_DOWN) {
            uint64_t step = action == INPUT_PAGE_DOWN ? PREVIEW_SIZE * 16384 : PREVIEW_SIZE;
            offset = last - offset < step ? last : offset + step;
        }
        if (offset != app->preview_offset) preview(app, offset);
        return;
    }
    if (app->view == APP_OPEN_WITH || app->view == APP_SORT || app->view == APP_SPACE) {
        unsigned count = app->view == APP_SORT ? BROWSER_MTIME_DESC + 1 : OPEN_COUNT;
        if (action == INPUT_BACK || action == INPUT_MENU) app->view = APP_BROWSER;
        else if (app->view == APP_SPACE) {
            if (action == INPUT_ENTER) app->view = APP_BROWSER;
        } else if (action == INPUT_UP && app->menu_selected) --app->menu_selected;
        else if (action == INPUT_DOWN && app->menu_selected + 1 < count) ++app->menu_selected;
        else if (action == INPUT_ENTER) {
            if (app->view == APP_OPEN_WITH) launch_file(app);
            else {
                app->view = APP_BROWSER;
                fs_result(app, browser_sort(&app->browser, (BrowserSort)app->menu_selected));
            }
        }
        return;
    }
    if (app->view == APP_MENU || app->view == APP_PICKER_MENU) {
        bool picker = app->view == APP_PICKER_MENU;
        if (action == INPUT_BACK || action == INPUT_MENU) app->view = picker ? APP_PICKER : APP_BROWSER;
        else if (action == INPUT_UP && app->menu_selected) --app->menu_selected;
        else if (action == INPUT_DOWN && app->menu_selected + 1 < (picker ? 2u : MENU_COUNT)) ++app->menu_selected;
        else if (action == INPUT_PAGE_DOWN && !picker) {
            app->menu_selected += BROWSER_ROWS;
            if (app->menu_selected >= MENU_COUNT) app->menu_selected = MENU_COUNT - 1;
        } else if (action == INPUT_PAGE_UP && !picker)
            app->menu_selected = app->menu_selected >= BROWSER_ROWS ? app->menu_selected - BROWSER_ROWS : 0;
        else if (action == INPUT_ENTER) {
            if (!picker) menu_action(app);
            else if (!app->menu_selected) edit_name(app, EDIT_FOLDER, "");
            else restore_source(app);
        }
        return;
    }
    if (action == INPUT_MENU) {
        app->view = app->view == APP_PICKER ? APP_PICKER_MENU : APP_MENU;
        app->menu_selected = 0;
        return;
    }
    if (app->view == APP_PICKER && action == INPUT_CHARACTER &&
        (event.character == 's' || event.character == 'S')) { switch_storage(app); return; }
    if (app->view == APP_PICKER && action == INPUT_CHARACTER &&
        (event.character == 'u' || event.character == 'U')) {
        if (app->state != APP_LIST) return;
        result = start_item(app);
        if (result != FS_OK) set_message(app, app_result_message(result));
        return;
    }
    if (action == INPUT_REFRESH) { app_refresh(app); return; }
    if (action == INPUT_BACK) {
        if (app->browser.filter[0]) {
            fs_result(app, browser_search(&app->browser, ""));
        } else if (browser_is_root(&app->browser)) {
            if (app->view == APP_PICKER) restore_source(app);
            else app->view = APP_HOME;
        } else {
            if (app->browser.kind == STORAGE_USB) result = acquire(app);
            if (result == FS_OK) result = browser_parent(&app->browser);
            fs_result(app, result);
        }
        return;
    }
    if (app->state != APP_LIST) return;
    if (app->view == APP_BROWSER && action == INPUT_CHARACTER && event.character == ' ') {
        fs_result(app, browser_toggle(&app->browser));
        return;
    }
    if (action == INPUT_RIGHT && app->view == APP_BROWSER) { details(app); return; }
    if (action == INPUT_ENTER) {
        if (!app->browser.count) return;
        if (!app->browser.entries[app->browser.selected].is_directory) { open_with(app); return; }
        result = browser_enter(&app->browser);
    } else if (action == INPUT_UP || action == INPUT_DOWN ||
               action == INPUT_PAGE_UP || action == INPUT_PAGE_DOWN) {
        bool up = action == INPUT_UP || action == INPUT_PAGE_UP;
        bool page = action == INPUT_PAGE_UP || action == INPUT_PAGE_DOWN;
        result = browser_move(&app->browser, up ? -1 : 1, page);
    }
    fs_result(app, result);
}
