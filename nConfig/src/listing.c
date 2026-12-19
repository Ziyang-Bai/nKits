#include "listing.h"
#include "files.h"
#include "recycle.h"
#include "settings.h"
#include "ui.h"
#include "../../common/config_path.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define L(en, zh, fr) ui_text(en, zh, fr)
#define LISTING_KEY "document_listing"

enum { SORT_SYSTEM, SORT_NAME, SORT_SIZE, SORT_TYPE, SORT_MODIFIED };
enum { SORT_MASK = 7, DESCENDING = 8, SMART = 16, SHOW_HIDDEN = 32 };

bool listing_wrapped(const char *name) {
    const char *ext;
    size_t length = listing_extension(name, &ext);
    return length && ext[length];
}

static size_t file_type(const char *name, const char **ext) {
    size_t length = listing_extension(name, ext);
    /* A plain .tns has no association extension but still sorts as tns. */
    if (!length && **ext) {
        *ext = "tns";
        return 3;
    }
    return length;
}

static int compare_type(const char *a, const char *b) {
    const char *ext_a, *ext_b;
    size_t na = file_type(a, &ext_a), nb = file_type(b, &ext_b);
    int result = strncasecmp(ext_a, ext_b, na < nb ? na : nb);
    return result ? result : (na > nb) - (na < nb);
}

int listing_compare(const Listing *list, const ListingItem *a, const ListingItem *b) {
    if (a->directory != b->directory) return a->directory ? -1 : 1;
    if (list->descending) {
        const ListingItem *tmp = a;
        a = b;
        b = tmp;
    }
    if (list->sort == SORT_SIZE && a->size != b->size) return a->size < b->size ? -1 : 1;
    if (list->sort == SORT_MODIFIED && a->modified != b->modified)
        return a->modified < b->modified ? -1 : 1;
    if (list->sort == SORT_TYPE && !a->directory) {
        int type = compare_type(a->name, b->name);
        if (type) return type;
    }
    int name = strcasecmp(a->name, b->name);
    return name ? name : strcmp(a->name, b->name);
}

static char issue[FILENAME_MAX + 160];

static char *read_paths(char *path, const char **error) {
    const char *root = config_documents(get_documents_dir());
    if (!config_path(path, FILENAME_MAX, root, "hidden.cfg", NULL)) {
        *error = "Could not prepare nConfig settings";
        return NULL;
    }
    char *text;
    size_t size;
    bool exists;
    if (!files_read(path, &text, &size, &exists, issue, sizeof(issue))) {
        *error = issue;
        return NULL;
    }
    if (memchr(text, '\0', size)) {
        free(text);
        *error = "Invalid hidden.cfg";
        return NULL;
    }
    return text;
}

bool listing_load(Listing *list, const char **error) {
    char path[FILENAME_MAX];
    unsigned value = 0;
    if (!settings_number(LISTING_KEY, &value, false, error)) return false;
    list->sort = value & SORT_MASK;
    if (list->sort > SORT_MODIFIED) list->sort = SORT_SYSTEM;
    list->descending = value & DESCENDING;
    list->smart = value & SMART;
    list->show_hidden = value & SHOW_HIDDEN;
    list->hidden = read_paths(path, error);
    return list->hidden != NULL;
}

/* One relative path per line. Spaces and '#' are valid filename bytes. */
static char *find_path(char *text, const char *relative, bool descendants) {
    for (char *line = text; *line;) {
        size_t n = strcspn(line, "\r\n");
        if (n && !strncmp(line, relative, n) && (!relative[n] || (descendants && relative[n] == '/')))
            return line;
        line += n;
        line += strspn(line, "\r\n");
    }
    return NULL;
}

bool listing_excluded(const Listing *list, const char *relative) {
    const size_t n = sizeof(NCONFIG_TRASH_DIR) - 1;
    if (!strncmp(relative, NCONFIG_TRASH_DIR, n) && (!relative[n] || relative[n] == '/')) return true;
    return list && !list->show_hidden && find_path(list->hidden, relative, true);
}

bool listing_hidden(const char *path) {
    const char *root = config_documents(get_documents_dir());
    size_t n = strlen(root);
    return !strncmp(path, root, n) && path[n] == '/' && listing_excluded(documents_listing(), path + n + 1);
}

static void reload(void) {
    const char *error;
    if (!documents_reload(&error)) nconfig_error(error);
}

static bool toggle_path(const char *relative, bool remove_only) {
    char path[FILENAME_MAX];
    const char *error;
    char *text = read_paths(path, &error);
    if (!text) { nconfig_error(error); return false; }
    char *found = find_path(text, relative, false);
    if (!found && remove_only) { free(text); return false; }
    const char *title = found ? L("Unhide", "取消隐藏", "Afficher") : L("Hide", "隐藏", "Masquer");
    if (!nconfig_confirm(title, relative, L("Confirm", "确认", "Confirmer"))) { free(text); return false; }
    if (found) {
        char *end = found + strcspn(found, "\r\n");
        end += strspn(end, "\r\n");
        memmove(found, end, strlen(end) + 1);
    } else {
        size_t n = strlen(text), length = strlen(relative);
        char *next = realloc(text, n + length + 3);
        if (!next) { free(text); nconfig_error("Out of memory"); return false; }
        text = next;
        if (n && text[n - 1] != '\n') text[n++] = '\n';
        memcpy(text + n, relative, length);
        strcpy(text + n + length, "\n");
    }
    bool saved = files_save(path, text, strlen(text), issue, sizeof(issue));
    free(text);
    if (saved) reload();
    else nconfig_error(issue);
    return saved;
}

void listing_toggle(const char *path) {
    const char *root = config_documents(get_documents_dir());
    size_t prefix = strlen(root) + 1;
    if (strlen(path) <= prefix || !files_within(path, root) || strpbrk(path, "\r\n")) {
        nconfig_error("Invalid path");
        return;
    }
    char relative[FILENAME_MAX];
    strcpy(relative, path + prefix);
    size_t n = strlen(relative);
    if (relative[n - 1] == '/') relative[n - 1] = '\0';
    toggle_path(relative, false);
}

static bool options(const char *title, const Listing *list) {
    const char *sorts[] = {L("System", "系统默认", "Système"), L("Name", "名称", "Nom"),
        L("Size", "大小", "Taille"), L("Type", "类型", "Type"), L("Last modified", "修改时间", "Date de modification"), NULL};
    const char *orders[] = {L("Ascending", "升序", "Croissant"), L("Descending", "降序", "Décroissant"), NULL};
    int sort = list->sort, descending = list->descending, smart = list->smart, show = list->show_hidden;
    UiField fields[] = {
        {.type = UI_FIELD_CHECK, .label = L("Smart extensions (a.txt.tns → a.txt)", "智能扩展名 (a.txt.tns → a.txt)",
            "Extensions auto (a.txt.tns → a.txt)"), .value = &smart},
        {.type = UI_FIELD_CHOICE, .label = L("Sort by", "排序方式", "Trier par"), .value = &sort, .choices = sorts},
        {.type = UI_FIELD_CHOICE, .label = L("Custom order", "自定义排序方向", "Ordre personnalisé"),
            .value = &descending, .choices = orders},
        {.type = UI_FIELD_CHECK, .label = L("Show hidden files and folders", "显示隐藏的文件和文件夹", "Afficher les éléments masqués"),
            .value = &show}
    };
    if (!ui_form(title, fields, 4)) return false;
    unsigned value = sort | (descending ? DESCENDING : 0) | (smart ? SMART : 0) | (show ? SHOW_HIDDEN : 0);
    const char *error;
    if (!settings_number(LISTING_KEY, &value, true, &error)) { nconfig_error(error); return false; }
    reload();
    return true;
}

void listing_page(UiCanvas *canvas) {
    const char *title = L("View and hidden items", "显示与隐藏项目", "Affichage et éléments masqués");
    unsigned selected = 0;
    for (;;) {
        Listing list;
        const char *error;
        if (!listing_load(&list, &error)) { nconfig_error(error); return; }
        unsigned count = 2;
        for (char *p = list.hidden; *p; ++p) if (*p == '\n' || *p == '\r') ++count;
        const char **items = malloc(count * sizeof(*items));
        if (!items) { free(list.hidden); nconfig_error("Out of memory"); return; }
        items[0] = L("Extensions, sorting and visibility", "扩展名、排序与可见性", "Extensions, tri et visibilité");
        count = 1;
        for (char *p = strtok(list.hidden, "\r\n"); p; p = strtok(NULL, "\r\n")) items[count++] = p;
        if (selected >= count) selected = count - 1;
        int choice = ui_menu(canvas, title, items, count, selected);
        bool changed = choice == 0 ? options(items[0], &list) : choice > 0 && toggle_path(items[choice], true);
        free(items);
        free(list.hidden);
        if (choice < 0) return;
        selected = choice;
        if (changed) refresh_osscr();
    }
}
