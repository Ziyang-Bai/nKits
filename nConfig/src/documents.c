#include "documents.h"
#include "listing.h"
#include "recycle.h"
#include "common/browser.h"
#include "file_tools.h"
#include "common/draw.h"
#include "open_file.h"
#include "settings.h"
#include "common/language.h"
#include "common/resident.h"
#include "resident_build.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#define DOCUMENTS_ID 0x6e434446u
#define DOCUMENTS_KEY "show_non_tns"
#define JUMP 0xe51ff004u

extern uint32_t documents_filter[], documents_display[], documents_rename[],
                documents_length[], documents_select[], documents_menu[], documents_command[];
extern uint32_t documents_sort[], *documents_folders, *documents_files, *documents_skip;
extern uint32_t documents_delete[];
extern uint32_t *documents_collector, *documents_encode, *documents_cleanup;
extern int (*documents_pick)(void *, char **, char **);
extern const char *documents_root;

typedef int (*Compare)(const ListingItem *, const ListingItem *);
static uint32_t *measure_label, *draw_label;

typedef struct {
    volatile uint32_t *site;
    uint32_t *target;
    uint32_t original[2];
} Patch;

typedef struct {
    Patch patches[10];
    bool enabled, recycle;
    Listing listing;
} Documents;

static Documents storage, *state;
static bool retained;

static bool literal_name(const char *name) {
    size_t length = strlen(name);
    return length <= 4 || strcmp(name + length - 4, ".tns");
}

bool documents_literal_name(const ListingItem *item) {
    return item->directory || !item->name || literal_name(item->name);
}

const Listing *documents_listing(void) {
    return state && state->enabled ? &state->listing : NULL;
}

bool documents_hidden(const char *name, const char *folder) {
    char relative[FILENAME_MAX];
    return browser_join_path(relative, sizeof(relative), folder, name) &&
           listing_excluded(&state->listing, relative);
}

/* The same converter also initializes the rename editor and file operations. */
bool documents_full_name(const ListingItem *item, const uint32_t *caller) {
    if (!documents_root[1]) return item->directory;
    return !state->listing.smart || item->directory || !item->name ||
           (caller != measure_label && caller != draw_label) || !listing_wrapped(item->name);
}

static int compare_items(const ListingItem *a, const ListingItem *b) {
    return listing_compare(&state->listing, a, b);
}

Compare documents_order(Compare native) {
    return documents_root[1] && state->listing.sort ? compare_items : native;
}

static uint32_t **context;
static void (*hide_menu)(int);
/* OS picker strings use the native heap. SDK malloc adds an alignment prefix. */
static void *(*native_alloc)(size_t);
static void (*native_free)(void *);
static void (*open_document)(int);
static const char *native_path;

static void *browser(void) {
    uint32_t *pcl = *context;
    if (!pcl || pcl[0x66c / 4] || !documents_root[1]) return NULL;
    const uint32_t *views = (const uint32_t *)pcl[0x6e4 / 4];
    if (!views || (views[7] & 0xff) != 4) return NULL;
    return (void *)views[4];
}

static bool absolute_path(char *path, const char *folder, const char *name) {
    if (!folder) return false;
    int n = snprintf(path, FILENAME_MAX, "%s%s%s", documents_root, folder, name ? name : "");
    return n > 0 && n < FILENAME_MAX;
}

static void open_error(void) {
    show_msgbox("nConfig", ui_text(
        "Cannot open file. Check the program and file association.",
        "无法打开文件。请检查程序和文件关联。",
        "Ouverture impossible. Vérifiez le programme et l'association."));
}

static void launch(const char *program, const char *path) {
    char cwd[FILENAME_MAX];
    if (!getcwd(cwd, sizeof(cwd))) { open_error(); return; }
    bool opened = *program ? open_program(program, path) : open_file(path);
    chdir(cwd);
    if (!opened) open_error();
    else if (*path && literal_name(path)) quick_record(path);
}

/* A search result can be in another folder. Supply the same owned strings
   as the browser so the OS still handles unsaved documents and associations. */
int documents_choose(void *view, char **folder, char **name) {
    if (!native_path) return documents_pick(view, folder, name);
    const char *relative = native_path + strlen(documents_root);
    native_path = NULL;
    const char *base = strrchr(relative, '/');
    base = base ? base + 1 : relative;
    *folder = native_alloc(base - relative + 1);
    *name = native_alloc(strlen(base) + 1);
    if (!*folder || !*name) {
        native_free(*folder);
        native_free(*name);
        open_error();
        return 0;
    }
    strcpy(*name, base);
    memcpy(*folder, relative, base - relative);
    (*folder)[base - relative] = 0;
    return 1;
}

bool documents_open(const char *folder, const char *name) {
    if (!name || !*name || !literal_name(name)) return false;
    char path[FILENAME_MAX];
    if (absolute_path(path, folder, name)) launch("", path);
    else open_error();
    return true;
}

static void tools(enum FileAction action, const char *path) {
    QuickLaunch choice = {0};
    uint16_t *screen = malloc(320 * 240 * sizeof(*screen));
    if (!screen || !resident_copy_screen(screen)) {
        free(screen);
        show_msgbox("nConfig", ui_error("Out of memory"));
        return;
    }
    unsigned mask = resident_lock();
    resident_unlock(mask | 0x80u);
    bool refresh = action == FILE_HIDE || action == FILE_VIEW;
    if (action == FILE_TRASH || action == FILE_RECYCLE)
        refresh = recycle_tools(action == FILE_TRASH ? path : NULL);
    else file_tools(action, path, &choice);
    wait_no_key_pressed();
    lcd_blit(screen, SCR_320x240_565);
    resident_unlock(mask);
    free(screen);
    if (refresh) refresh_osscr();
    if (choice.program[0] || (choice.path[0] && literal_name(choice.path))) {
        launch(choice.program, choice.path);
        if (action == FILE_CREATE) refresh_osscr();
    } else if (choice.path[0]) {
        native_path = choice.path;
        open_document(0x1b59);
        native_path = NULL;
    }
}

void documents_launch_tools(void) {
    if (resident_documents_allowed()) tools(FILE_LAUNCHER, NULL);
}

static bool selected(enum FileAction action) {
    void *view = browser();
    char *folder = NULL, *name = NULL, path[FILENAME_MAX];
    if (!view || !documents_pick(view, &folder, &name)) return false;
    bool ok = (action != FILE_OPEN_WITH || name) && absolute_path(path, folder, name);
    native_free(folder);
    native_free(name);
    if (ok) tools(action, path);
    return ok;
}

bool documents_trash(void *view) {
    if (!state->recycle || !view || view != browser()) return false;
    char *folder = NULL, *name = NULL, path[FILENAME_MAX];
    if (!documents_pick(view, &folder, &name)) return false;
    bool usb = folder && !strncasecmp(folder, "USB/", 4);
    bool ok = absolute_path(path, folder, name);
    native_free(folder);
    native_free(name);
    if (usb) return false;
    if (ok) tools(FILE_TRASH, path);
    else show_msgbox("nConfig", ui_error("Path too long"));
    return true;
}

/* Native menu rows start after the handle's ID. The enable check uses the
   low 16 bits of a command, whereas selection delivers the full word. */
typedef struct {
    uint32_t id, kind, resource, literal;
    uint16_t *text;
    uint32_t icon_resource, icon, image, flags, command, description, reserved;
} MenuItem;

typedef struct {
    uint32_t id;
    MenuItem items[30];
    uint32_t layout[4], count;
    uint32_t selection, flags, visible, x, y, width, height, window;
} Menu;

static const struct {
    enum FileAction action;
    const char *label[3];
} commands[] = {
    {FILE_CREATE, {"New file...", "新建文件…", "Nouveau fichier…"}},
    {FILE_OPEN_WITH, {"Open with...", "打开方式…", "Ouvrir avec…"}},
    {FILE_SEARCH, {"Find files...", "搜索文件…", "Rechercher des fichiers…"}},
    {FILE_RECENT, {"Recent and pinned", "最近与固定", "Récents et épinglés"}},
    {FILE_PIN, {"Pin file", "固定文件", "Épingler le fichier"}},
    {FILE_PROPERTIES, {"Properties", "文件属性", "Propriétés"}},
    {FILE_FOLDERS, {"Favorite folders...", "文件夹收藏…", "Dossiers favoris…"}},
    {FILE_HIDE, {"Hide / unhide", "隐藏 / 取消隐藏", "Masquer / afficher"}},
    {FILE_VIEW, {"View and sorting...", "显示与排序…", "Affichage et tri…"}},
    {FILE_RECYCLE, {"Recycle bin...", "回收站…", "Corbeille…"}}
};

#define COMMAND_COUNT (sizeof(commands) / sizeof(commands[0]))
#define FILE_COMMAND 0x6e001b94u
static Menu *active, *original_file;
static Menu files;
static uint16_t labels[COMMAND_COUNT][32];

static void insert_item(Menu *menu, unsigned index, MenuItem item) {
    memmove(menu->items + index + 1, menu->items + index,
            (menu->count - index) * sizeof(item));
    menu->items[index] = item;
    ++menu->count;
}

void documents_set_menu(Menu *menu) {
    if (active) {
        if (original_file) {
            active->items[1].command = (uintptr_t)original_file;
            original_file = NULL;
        } else {
            --active->count;
            memmove(active->items + 6, active->items + 7, (active->count - 6) * sizeof(MenuItem));
            active->items[active->count] = (MenuItem){0};
        }
        active = NULL;
    }
    if (!menu || !browser() || !menu->count) return;
    MenuItem *first = menu->items;
    if (first->kind == 3 && (uintptr_t)first->text == 0x1b3) {
        /* Doc shares its File menu with other pages. Only redirect this opening. */
        MenuItem *file = &menu->items[1];
        if (menu->count < 2 || file->kind != 1 || (uintptr_t)file->text != 0x12) return;
        Menu *native = (Menu *)file->command;
        if (!native || native->count < 4 || native->count + COMMAND_COUNT + 1 > 30 ||
            native->items[0].command != 0x1b58 || native->items[1].command != 0x1b5a ||
            native->items[3].kind != 2) return;
        original_file = native;
        files = *native;
        files.items[files.count++] = native->items[3];
        file->command = (uintptr_t)&files;
    } else if (first->id == 0x1b74 && menu->count > 6 && menu->count < 30 &&
               menu->items[5].command == 0x1b5e && menu->items[6].kind == 2) {
        /* Menu is flat. Use the OS File caption and icon after Send. */
        files = (Menu){
            .layout = {0, 0, -1, 0}, .selection = -1, .visible = 1,
            .x = -1, .y = -1, .width = 16, .height = 16
        };
        insert_item(menu, 6, (MenuItem){
            .kind = 1, .resource = 0x73797374, .text = (uint16_t *)0x12,
            .icon_resource = -1, .icon = 0x39, .command = (uintptr_t)&files
        });
    } else return;
    active = menu;
    for (unsigned i = 0; i < COMMAND_COUNT; ++i) {
        uint32_t command = FILE_COMMAND | (i << 16);
        unsigned index = files.count;
        if (original_file && commands[i].action == FILE_CREATE) index = 1;
        if (original_file && commands[i].action == FILE_OPEN_WITH) index = 3;
        insert_item(&files, index, (MenuItem){
            .id = command, .literal = 1, .text = labels[i],
            .icon_resource = -1, .icon = -1, .command = command
        });
    }
}

bool documents_dispatch(uint32_t command) {
    unsigned i = (command >> 16) & 255;
    if (!active || i >= COMMAND_COUNT || (command & 0xff00ffffu) != FILE_COMMAND) return false;
    hide_menu(1);
    enum FileAction action = commands[i].action;
    if (action == FILE_RECYCLE || action == FILE_VIEW || action == FILE_RECENT)
        tools(action, NULL);
    else selected(action);
    return true;
}

static void event(void *data, struct s_ns_event *key) {
    Documents *docs = data;
    /* The OS translates Ctrl+Enter to a distinct key with no ASCII code. */
    if (!docs->enabled || key->type != 8 || key->key != 0xa6 ||
        (key->modifiers & ~0x10u) != 4) return;
    unsigned mask = resident_lock();
    resident_unlock(mask & ~0xc0u);
    if (selected(FILE_OPEN_WITH)) key->type = 0;
    resident_unlock(mask);
}

static uint32_t *call(uint32_t *site) {
    if ((*site >> 24) != 0xeb) return NULL;
    uintptr_t address = (uintptr_t)site + 8 + ((int32_t)(*site << 8) >> 6);
    return address >= 0x10000000u && address < 0x11000000u ? (uint32_t *)address : NULL;
}

static Patch redirect(uint32_t *site, uint32_t *gate) {
    gate[0] = (uintptr_t)(site + 2);
    return (Patch){site, gate + 1, {site[0], site[1]}};
}

static bool bind_native(Documents *docs) {
    /* CX II 6.4.0.74: directory enumerator, item label, rename and the
       My Documents branch of refresh_docbrowser(0x1b59). */
    uint32_t *enumerate, *encode, *rename, *cleanup, *toolbar, *remove;
    switch (*(const uint32_t *)0x10000020u) {
        case 0x1042aee0u:
            enumerate = (uint32_t *)0x10300f08u;
            encode = (uint32_t *)0x10323f14u;
            rename = (uint32_t *)0x105fc244u;
            cleanup = (uint32_t *)0x10337eccu;
            toolbar = (uint32_t *)0x102889d0u;
            remove = (uint32_t *)0x1031115cu;
            break;
        case 0x10429ec0u:
            enumerate = (uint32_t *)0x10300138u;
            encode = (uint32_t *)0x10322ef4u;
            rename = (uint32_t *)0x105fb0a4u;
            cleanup = (uint32_t *)0x10336eacu;
            toolbar = (uint32_t *)0x10287fc0u;
            remove = (uint32_t *)0x103101bcu;
            break;
        default: return false;
    }
    uint32_t *filter = enumerate + 0x4c / 4;
    uint32_t *collector = encode + 0x139c / 4;
    uint32_t *tree = collector + 0xb8 / 4;
    uint32_t *folders = tree + 0x90 / 4, *files_call = tree + 0x220 / 4;
    uint32_t *measure = rename - 0x1130 / 4, *draw = rename - 0xc60 / 4;
    uint32_t *sort = encode + 0x3004 / 4;
    uint32_t *sort_full = encode + 0x2ee4 / 4;
    uint32_t *display = encode + 0x3d2c / 4;
    uint32_t *length = rename + 0xa4 / 4;
    uint32_t *select = cleanup + 0xd4 / 4;
    uint32_t *pick = call(select + 1);
    uint32_t *menu = call(toolbar + 0x80 / 4);
    uint32_t *command = toolbar + 0x2a0 / 4;
    if (remove[0] != 0xe92d47f0u || remove[1] != 0xe59fa1a8u ||
        remove[2] != 0xe24ddf4au || remove[3] != 0xe59a2000u ||
        remove[4] != 0xe1a06000u || remove[11] != 0xe5963374u) return false;
    if (!menu || menu[2] != 0xe1a05000u || menu[3] != 0xe5943000u ||
        menu[6] != 0xe583566cu || menu[16] != cleanup[0x2e0 / 4] ||
        command[0] != 0xe59d3004u || command[1] != 0xe3530000u ||
        command[2] != 0x0affffe8u || call(command + 10) != toolbar - 0x90 / 4)
        return false;
    if (enumerate[0] != 0xe92d4ff0u || enumerate[2] != 0xe24dd04cu ||
        enumerate[11] != 0xe1a01005u || filter[4] != 0x0afffff2u ||
        tree[1] != 0xe1a0a002u || call(folders) != collector - 8 || call(files_call) != collector - 8 ||
        enumerate[1] != 0xe1a07000u || enumerate[4] != 0xe1a09001u ||
        enumerate[5] != 0xe1a0a002u || filter[0] != 0xe2771001u ||
        filter[1] != 0x33a01000u || filter[2] != 0xebffffc3u ||
        collector[-1] != (uintptr_t)collector || collector[0] != 0xe92d4070u ||
        collector[1] != 0xe5913000u || sort[0] != 0xe1a00005u ||
        sort[1] != 0xebfff0a0u || sort[3] != 0xebffff44u || sort[13] != 0xebfff2fcu ||
        sort_full[0] != sort[0] || sort_full[1] != 0xebfff0e8u ||
        sort_full[3] != 0xe1a03004u || sort_full[4] != 0xe3a0201cu ||
        display[-8] != 0xe92d45f0u || display[-6] != 0xe24ddf43u ||
        call(measure) != display - 8 || call(draw) != display - 8 || display[0] != 0xe59a0004u ||
        display[1] != 0xe3500000u || display[2] != 0x0a000010u ||
        display[3] != 0xe59a0000u || rename[0] != 0xe5971004u ||
        call(rename + 1) != encode || encode[0] != 0xe92d4070u ||
        rename[2] != 0xe1a08000u || length[0] != 0xe5970004u ||
        length[1] != 0xe3500000u || length[2] != 0x1a000006u ||
        select[-2] != 0xe5920010u || select[-1] != 0xe28d1018u ||
        select[0] != 0xe28d2014u || !pick || (*pick >> 24) != 0xea ||
        select[2] != 0xeaffff9bu || cleanup[0] != 0xe59d0018u || cleanup[1] != 0xe3500000u)
        return false;

    documents_root = get_documents_dir();
    documents_collector = collector;
    documents_folders = folders + 1;
    documents_files = files_call + 1;
    documents_skip = enumerate + 11;
    measure_label = measure + 1;
    draw_label = draw + 1;
    documents_encode = encode;
    documents_pick = (void *)pick;
    context = (uint32_t **)menu[16];
    hide_menu = (void *)call(command + 10);
    for (unsigned i = 0; i < COMMAND_COUNT; ++i)
        ui_utf8_to_u16(commands[i].label[ui_language()], labels[i], 32);
    documents_cleanup = cleanup;
    *docs = (Documents){.patches = {
        redirect(filter, documents_filter),
        /* The name sort temporarily cuts at the last dot and always writes it
           back. Use the same comparator on intact names, including dotless ones. */
        {sort, sort_full, {sort[0], sort[1]}},
        redirect(sort_full + 3, documents_sort),
        redirect(display, documents_display),
        redirect(rename, documents_rename),
        redirect(length, documents_length),
        redirect(select, documents_select),
        redirect(remove + 2, documents_delete),
        redirect(menu + 2, documents_menu),
        redirect(command, documents_command)
    }};
    return true;
}

static bool apply(bool enabled, const char **error) {
    if (!state) {
        if (!enabled) return true;
        if (!bind_native(&storage)) {
            *error = "Native file browser unsupported";
            return false;
        }
        bool fresh;
        state = resident_install(DOCUMENTS_ID, NKITS_BUILD_ID, &storage, sizeof(storage),
                                 NULL, event, &fresh, error);
        if (!state) return false;
        retained |= fresh;
        if (fresh) {
            native_alloc = resident_native(e_malloc);
            native_free = resident_native(e_free);
            open_document = resident_native(e_refresh_docbrowser);
        }
    }
    if (state == &storage && (!native_alloc || !native_free || !open_document)) {
        *error = "Native file browser unsupported";
        return false;
    }
    Listing listing = {0};
    bool recycle = false;
    if (enabled && (!settings_flag("recycle_bin", &recycle, false, error) ||
                    !listing_load(&listing, error))) return false;
    unsigned mask = resident_lock();
    size_t count = sizeof(state->patches) / sizeof(state->patches[0]);
    /* Validate the whole group before changing any site. A partially restored
       browser could append .tns to a raw file selected for rename. */
    for (size_t i = 0; i < count; ++i) {
        Patch *p = &state->patches[i];
        if (p->site[0] != (state->enabled ? JUMP : p->original[0]) ||
            p->site[1] != (state->enabled ? (uintptr_t)p->target : p->original[1])) {
            resident_unlock(mask);
            free(listing.hidden);
            *error = "Native file browser changed; restart calculator";
            return false;
        }
    }
    if (enabled != state->enabled) {
        for (size_t i = 0; i < count; ++i) {
            Patch *p = &state->patches[i];
            p->site[1] = enabled ? (uintptr_t)p->target : p->original[1];
            p->site[0] = enabled ? JUMP : p->original[0];
        }
        clear_cache();
        state->enabled = enabled;
    }
    char *old = state->listing.hidden;
    state->listing = listing;
    state->recycle = recycle;
    resident_unlock(mask);
    free(old);
    return true;
}

bool documents_reload(const char **error) {
    *error = NULL;
    return apply(documents_enabled(), error);
}

bool documents_init(const char **error) {
    *error = NULL;
    state = NULL;
    bool enabled = false;
    if (!settings_flag(DOCUMENTS_KEY, &enabled, false, error)) return false;
    if (!enabled) return true;
    state = resident_find(DOCUMENTS_ID, NKITS_BUILD_ID, sizeof(storage), error);
    return !*error && apply(true, error);
}

bool documents_enabled(void) {
    return state && state->enabled;
}

bool documents_recycle_enabled(void) {
    if (documents_enabled()) return state->recycle;
    bool enabled = false;
    const char *error;
    return settings_flag("recycle_bin", &enabled, false, &error) && enabled;
}

bool documents_set_recycle(bool enabled, const char **error) {
    *error = NULL;
    if (!settings_flag("recycle_bin", &enabled, true, error)) return false;
    if (state) state->recycle = enabled;
    return true;
}

bool documents_retained(void) {
    return retained;
}

bool documents_set_enabled(bool enabled, const char **error) {
    *error = NULL;
    bool previous = documents_enabled();
    if (!apply(enabled, error)) return false;
    if (!settings_flag(DOCUMENTS_KEY, &enabled, true, error)) {
        apply(previous, error);
        return false;
    }
    refresh_osscr();
    return true;
}
