#include "quick.h"
#include "files.h"
#include "settings.h"
#include "ui.h"
#include "common/config_path.h"
#include "common/repeat.h"
#include "common/resident.h"
#include "common/settings_menu.h"
#include "common/ui.h"
#include "resident_build.h"

#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#define L(en, zh, fr) ui_text(en, zh, fr)
#define LAUNCHER_ID 0x6e43514cu
#define LAUNCHER_KEY "quick_launch_menu"
#define RECENT_LIMIT 10

typedef struct {
    SettingsMenu menu;
    void (*action)(void *, unsigned, unsigned);
    volatile bool pending;
} Launcher;

static Launcher storage, *state;
static bool retained;

static void menu_action(void *button, unsigned command, unsigned event) {
    (void)button; (void)command;
    if (storage.menu.enabled && (event == 0x14c0bu || event == 0x14c0du))
        storage.pending = true;
}

static bool tick(void *context) {
    Launcher *launcher = context;
    return launcher->pending;
}

static void launcher_event(void *context, struct s_ns_event *event) {
    Launcher *launcher = context;
    /* Let Home finish closing its menu before starting a foreground program. */
    if (!launcher->pending || event->type) return;
    unsigned mask = resident_lock();
    launcher->pending = false;
    resident_unlock(mask & ~0xc0u);
    documents_launch_tools();
    resident_unlock(mask);
}

static bool apply(bool enabled, const char **error) {
    if (!state) {
        if (!enabled) return true;
        bool fresh;
        storage.action = menu_action;
        state = resident_install(LAUNCHER_ID, NKITS_BUILD_ID, &storage, sizeof(storage),
                                 tick, launcher_event, &fresh, error);
        if (!state) return false;
        retained |= fresh;
    }
    if (!settings_menu(&state->menu, SETTINGS_LAUNCHER, enabled, state->action, error)) return false;
    if (!enabled) state->pending = false;
    return true;
}

bool launcher_init(const char **error) {
    *error = NULL;
    bool enabled = false;
    if (!settings_flag(LAUNCHER_KEY, &enabled, false, error)) return false;
    return apply(enabled, error);
}

bool launcher_enabled(void) {
    return state && state->menu.enabled;
}

bool launcher_set_enabled(bool enabled, const char **error) {
    *error = NULL;
    bool previous = launcher_enabled();
    if (!apply(enabled, error)) return false;
    if (settings_flag(LAUNCHER_KEY, &enabled, true, error)) return true;
    const char *rollback;
    if (!apply(previous, &rollback))
        *error = L("Cannot save or restore Quick launch", "无法保存或恢复快捷启动器设置", "Impossible d’enregistrer ou de restaurer le lanceur");
    return false;
}

bool launcher_retained(void) {
    return retained;
}

static const char *const builtins[] = {
    "nedit.tns", "nhex.tns", "nclock.tns", "nsee.tns", "nTexts.tns"
};

typedef struct {
    char file[FILENAME_MAX];
    char *data;
    const char **paths;
    unsigned count, pinned;
} QuickList;

static char issue[FILENAME_MAX + 160];
enum ListKind { RECENT, PROGRAMS, FOLDERS };
static unsigned cursor[3];

static const char *base_name(const char *path) {
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

static bool allowed(const char *path, enum ListKind kind) {
    const char *root = config_documents(get_documents_dir());
    if (!files_within(path, root) || !strcmp(path, root) || strpbrk(path, "\\\r\n")) return false;
    const char *name = base_name(path), *ext = strrchr(name, '.');
    if (!*name) return false;
    if (kind == FOLDERS) return true;
    if (kind == PROGRAMS) return ext && ext != name && !strcasecmp(ext, ".tns");
    return !ext || ext == name || strcmp(ext, ".tns");
}

static unsigned find_path(const QuickList *list, const char *path) {
    unsigned i = 0;
    while (i < list->count && strcmp(list->paths[i], path)) ++i;
    return i;
}

static void release(QuickList *list) {
    free(list->paths);
    free(list->data);
}

static bool load(QuickList *list, enum ListKind kind, const char **error) {
    bool apps = kind == PROGRAMS;
    bool exists;
    size_t size;
    const char *root = config_documents(get_documents_dir());
    const char *file = kind == FOLDERS ? "nconfig-folders.cfg" : apps ? "nconfig-apps.cfg" : "nconfig-recent.cfg";
    if (!config_path(list->file, sizeof(list->file), root, file, NULL)) {
        *error = "Could not prepare nConfig settings";
        return false;
    }
    if (!files_read(list->file, &list->data, &size, &exists, issue, sizeof(issue))) {
        *error = issue;
        return false;
    }
    const unsigned defaults = sizeof(builtins) / sizeof(*builtins);
    size_t lines = !exists && apps ? defaults : 0;
    for (size_t i = 0; i < size; ++i)
        if (list->data[i] == '\n' || list->data[i] == '\r') ++lines;
    /* Include an unterminated last line and one slot for insertion. */
    list->paths = malloc((lines + 2) * sizeof(*list->paths));
    if (!list->paths) {
        free(list->data);
        *error = "Out of memory";
        return false;
    }
    list->count = list->pinned = 0;
    if (!exists && apps) {
        memcpy(list->paths, builtins, sizeof(builtins));
        list->count = list->pinned = defaults;
        return true;
    }
    /* A '+' marks a pin. Keep paths literal, including spaces, '#' and '='. */
    char *p = list->data;
    while (*p) {
        bool pin = *p == '+';
        if (pin) ++p;
        char *path = p;
        p += strcspn(p, "\r\n");
        while (*p == '\r' || *p == '\n') *p++ = '\0';
        if (pin && list->count != list->pinned) continue;
        if (!pin && (kind != RECENT || list->count - list->pinned >= RECENT_LIMIT)) continue;
        if (apps && *path != '/') {
            unsigned i = 0;
            while (i < defaults && strcmp(path, builtins[i])) ++i;
            if (i == defaults) continue;
        } else if (!allowed(path, kind) || !strcmp(path, list->file)) continue;
        if (find_path(list, path) != list->count) continue;
        list->paths[list->count++] = path;
        if (pin) ++list->pinned;
    }
    return true;
}

static bool save(const QuickList *list, const char **error) {
    size_t size = list->pinned;
    for (unsigned i = 0; i < list->count; ++i) size += strlen(list->paths[i]) + 1;
    char *data = malloc(size ? size : 1);
    if (!data) { *error = "Out of memory"; return false; }
    char *p = data;
    for (unsigned i = 0; i < list->count; ++i) {
        if (i < list->pinned) *p++ = '+';
        const char *path = list->paths[i];
        size_t length = strlen(path);
        memcpy(p, path, length);
        p += length;
        *p++ = '\n';
    }
    bool ok = files_save(list->file, data, size, issue, sizeof(issue));
    free(data);
    if (!ok || issue[0]) *error = issue;
    return ok;
}

static bool add(QuickList *list, const char *path, bool app, bool pin,
                unsigned *index, const char **error) {
    if (!strcmp(path, list->file)) { *error = "Protected path"; return false; }
    unsigned at = find_path(list, path);
    if (app && at == list->count) at = find_path(list, base_name(path));
    *index = at;
    if (at < list->pinned) {
        if (!strcmp(list->paths[at], path)) return true;
        list->paths[at] = path;
    } else {
        if (at == list->count) ++list->count;
        else if (!pin && at == list->pinned) return true;
        *index = list->pinned;
        memmove(list->paths + *index + 1, list->paths + *index, (at - *index) * sizeof(*list->paths));
        list->paths[*index] = path;
        if (pin) ++list->pinned;
        if (list->count > list->pinned + RECENT_LIMIT) --list->count;
    }
    return save(list, error);
}

static bool check_file(const char *path, bool app, const char **error) {
    if (!allowed(path, app)) {
        *error = app ? L("Choose a .tns program in My Documents.", "请在我的文档中选择 .tns 程序。", "Choisissez un programme .tns dans Mes classeurs.") :
            L("Choose a non-.tns file in My Documents.", "请在我的文档中选择非 .tns 文件。", "Choisissez un fichier hors .tns dans Mes classeurs.");
        return false;
    }
    struct stat status;
    if (stat(path, &status) || !S_ISREG(status.st_mode)) {
        *error = L("File missing or inaccessible.", "文件不存在或无法访问。", "Fichier absent ou inaccessible.");
        return false;
    }
    return true;
}

static bool remember(const char *path, bool app, bool pin, const char **error) {
    *error = NULL;
    QuickList list;
    if (!check_file(path, app, error) || !load(&list, app, error)) return false;
    unsigned index;
    bool ok = add(&list, path, app, pin, &index, error);
    release(&list);
    return ok;
}

bool quick_pin(const char *path, bool app, const char **error) {
    return remember(path, app, true, error);
}

void quick_record(const char *path) {
    const char *error;
    remember(path, false, false, &error);
}

static const char *recent_title(void) {
    return L("Recent and pinned", "最近与固定", "Récents et épinglés");
}

static int choose(UiCanvas *canvas, const QuickList *list, enum ListKind kind, unsigned *selected) {
    bool apps = kind == PROGRAMS;
    const UiTheme *theme = ui_themes;
    const char *title = kind == FOLDERS ? L("Favorite folders", "文件夹收藏", "Dossiers favoris") :
                        apps ? L("Quick launch", "快捷启动器", "Lanceur") : recent_title();
    const char *actions[] = {
        apps ? recent_title() : L("Pin a file...", "固定文件…", "Épingler un fichier…"),
        apps ? L("Add program...", "添加程序…", "Ajouter un programme…") :
               L("Clear recent files", "清空最近记录", "Effacer les récents")
    };
    const t_key *const digits[] = {&KEY_NSPIRE_1, &KEY_NSPIRE_2, &KEY_NSPIRE_3, &KEY_NSPIRE_4, &KEY_NSPIRE_5};
    if (kind == FOLDERS) actions[0] = L("Add selected folder", "收藏所选文件夹", "Ajouter le dossier sélectionné");
    unsigned count = list->count + (kind == FOLDERS ? 1 : 2), top = 0;
    if (*selected >= count) *selected = count - 1;
    enum { BACK = 1, UP, DOWN, OPEN, MANAGE };
    KeyRepeat repeat = {0};
    wait_no_key_pressed();
    for (;;) {
        if (*selected < top) top = *selected;
        if (*selected >= top + UI_VISIBLE_ROWS - 1) top = *selected - (UI_VISIBLE_ROWS - 2);
        ui_canvas_begin(canvas);
        ui_draw_header(canvas->gc, theme, title);
        if (*selected < list->count)
            ui_draw_row_text(canvas->gc, list->paths[*selected], 8, UI_LIST_Y, 304, Regular9, theme->muted);
        for (unsigned i = top; i < count && i < top + UI_VISIBLE_ROWS - 1; ++i) {
            char line[FILENAME_MAX + 12];
            const char *text;
            if (i < list->count) {
                text = base_name(list->paths[i]);
                if (apps && i < 5) {
                    snprintf(line, sizeof(line), "%u. %s", i + 1, text);
                    text = line;
                } else if (!apps && i < list->pinned) {
                    snprintf(line, sizeof(line), "* %s", text);
                    text = line;
                }
            } else text = actions[i - list->count];
            ui_draw_row(canvas->gc, theme, UI_LIST_Y + (int)(i - top + 1) * UI_ROW_HEIGHT, text, i == *selected);
        }
        ui_draw_footer(canvas->gc, theme, L("Enter: open  Menu: edit  Esc: back", "Enter 打开  Menu 管理  Esc 返回", "Entrée : ouvrir  Menu : gérer  Échap : retour"));
        ui_canvas_end(canvas);
        lcd_blit(ui_canvas_pixels(canvas), SCR_320x240_565);
        int key;
        for (unsigned elapsed = 0; ; elapsed = 20) {
            if (isKeyPressed(KEY_NSPIRE_ESC)) key = BACK;
            else if (isKeyPressed(KEY_NSPIRE_UP)) key = UP;
            else if (isKeyPressed(KEY_NSPIRE_DOWN)) key = DOWN;
            else if (isKeyPressed(KEY_NSPIRE_ENTER) || isKeyPressed(KEY_NSPIRE_RET) ||
                     isKeyPressed(KEY_NSPIRE_CLICK)) key = OPEN;
            else if (isKeyPressed(KEY_NSPIRE_MENU) && *selected < list->count) key = MANAGE;
            else {
                key = 0;
                if (apps) for (unsigned i = 0; i < 5 && i < list->count; ++i)
                    if (isKeyPressed(*digits[i])) { *selected = i; key = OPEN; break; }
            }
            if (key_repeat(&repeat, key, key == UP || key == DOWN, elapsed)) break;
            msleep(20);
        }
        if (key == UP) *selected = *selected ? *selected - 1 : count - 1;
        else if (key == DOWN) *selected = (*selected + 1) % count;
        else {
            wait_no_key_pressed();
            return key == BACK ? -1 : key == MANAGE;
        }
    }
}

static void manage(UiCanvas *canvas, QuickList *list, enum ListKind kind, unsigned *selected,
                   const char **error) {
    unsigned at = *selected;
    const char *path = list->paths[at];
    bool pinned = at < list->pinned;
    const char *items[4];
    unsigned count = 0;
    int up = -1, down = -1;
    if (!pinned) items[count++] = L("Pin", "固定", "Épingler");
    if (pinned && at) {
        up = count;
        items[count++] = L("Move up", "上移", "Monter");
    }
    if (pinned && at + 1 < list->pinned) {
        down = count;
        items[count++] = L("Move down", "下移", "Descendre");
    }
    items[count++] = pinned && kind == RECENT ? L("Unpin", "取消固定", "Désépingler") :
        L("Remove from list", "从列表移除", "Retirer de la liste");
    items[count++] = L("Show path", "查看路径", "Afficher le chemin");
    int choice = ui_menu(canvas, base_name(path), items, count, 0);
    wait_no_key_pressed();
    if (choice < 0) return;
    if ((unsigned)choice == count - 1) {
        ui_message("nConfig", path);
        wait_no_key_pressed();
        return;
    }
    if (!pinned && !choice) {
        if (check_file(path, false, error)) add(list, path, false, true, selected, error);
        return;
    }
    if (choice == up || choice == down) {
        *selected = choice == up ? at - 1 : at + 1;
        list->paths[at] = list->paths[*selected];
        list->paths[*selected] = path;
    } else if (pinned && kind == RECENT) {
        *selected = --list->pinned;
        memmove(list->paths + at, list->paths + at + 1, (*selected - at) * sizeof(*list->paths));
        list->paths[*selected] = path;
        if (list->count > list->pinned + RECENT_LIMIT) --list->count;
    } else {
        --list->count;
        if (pinned) --list->pinned;
        memmove(list->paths + at, list->paths + at + 1, (list->count - at) * sizeof(*list->paths));
        if (at && at == list->count) --*selected;
    }
    save(list, error);
}

static void page(UiCanvas *canvas, enum ListKind kind, const char *directory, QuickLaunch *launch) {
    QuickList list;
    const char *error = NULL;
    bool apps = kind == PROGRAMS;
    unsigned *selected = &cursor[kind];
    if (!load(&list, kind, &error)) { nconfig_error(error); return; }
    for (;;) {
        int edit = choose(canvas, &list, kind, selected);
        if (edit < 0) break;
        unsigned at = *selected;
        bool reload = false;
        error = NULL;
        if (edit) {
            manage(canvas, &list, kind, selected, &error);
        } else if (kind == FOLDERS) {
            const char *folder = at < list.count ? list.paths[at] : directory;
            struct stat st;
            if (!allowed(folder, FOLDERS) || stat(folder, &st) || !S_ISDIR(st.st_mode))
                error = L("Choose a folder in My Documents.", "请选择我的文档中的文件夹。", "Choisissez un dossier dans Mes classeurs.");
            else if (at == list.count)
                reload = add(&list, folder, false, true, selected, &error);
            else if (nconfig_pick_in(folder, launch->path)) break;
            else launch->path[0] = '\0';
        } else if (at < list.count) {
            const char *path = list.paths[at];
            if ((apps && *path != '/') || check_file(path, apps, &error)) {
                strcpy(apps ? launch->program : launch->path, path);
                break;
            }
        } else if (apps && at == list.count) {
            page(canvas, RECENT, NULL, launch);
            if (*launch->path) break;
        } else if (!apps && at == list.count + 1) {
            const char *body = L("Clear history? Pinned files stay.", "清空最近记录？固定文件将保留。", "Effacer l’historique ? Les fichiers épinglés restent.");
            if (nconfig_confirm("nConfig", body, L("Clear", "清空", "Effacer")) && list.count > list.pinned) {
                list.count = list.pinned;
                *selected = list.count + 1;
                save(&list, &error);
            }
        } else {
            char path[FILENAME_MAX];
            if (nconfig_pick_file(path) && check_file(path, apps, &error))
                reload = add(&list, path, apps, true, selected, &error);
        }
        if (error) {
            nconfig_error(error);
            *selected = at;
        }
        if (reload || error) {
            release(&list);
            if (!load(&list, kind, &error)) { nconfig_error(error); return; }
        }
    }
    release(&list);
}

static void show_list(enum ListKind kind, const char *directory, QuickLaunch *launch) {
    launch->program[0] = launch->path[0] = '\0';
    UiCanvas canvas;
    if (!ui_canvas_open(&canvas)) { nconfig_error("Out of memory"); return; }
    page(&canvas, kind, directory, launch);
    ui_canvas_close(&canvas);
}

void quick_menu(bool apps, QuickLaunch *launch) {
    show_list(apps ? PROGRAMS : RECENT, NULL, launch);
}

void quick_folders(const char *directory, QuickLaunch *launch) {
    show_list(FOLDERS, directory, launch);
}
