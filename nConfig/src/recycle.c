#include "recycle.h"
#include "documents.h"
#include "files.h"
#include "ui.h"
#include "../../common/browser.h"
#include "../../common/config_path.h"
#include "../../common/resident.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#define L(en, zh, fr) ui_text(en, zh, fr)

static const char marker[] = "nConfig trash 1";

typedef struct {
    char tag[sizeof(marker)], payload[13], type;
    char original[FILENAME_MAX];
} Record;

typedef struct {
    char root[FILENAME_MAX], info[FILENAME_MAX], payload[FILENAME_MAX];
    const char *documents;
    Record record;
} Bin;

static const char *title(void) {
    return L("Recycle bin", "回收站", "Corbeille");
}

static bool inside(const char *path, const char *folder) {
    size_t n = strlen(folder);
    return !strncasecmp(path, folder, n) && (!path[n] || path[n] == '/');
}

static bool valid(const Bin *bin, const char *path) {
    if (!files_within(path, bin->documents) || inside(path, bin->root) || inside(bin->root, path))
        return false;
    const char *relative = path + strlen(bin->documents) + 1;
    if (inside(relative, "USB") || strpbrk(relative, "\\:*?\"<>|\r\n\t")) return false;
    /* REL can normalize a trailing dot or space. Check every component of
       the recorded path before using it to recreate a missing parent. */
    for (const char *p = relative; *p; ++p)
        if ((*p == '.' || *p == ' ') && (!p[1] || p[1] == '/')) return false;
    return path[strlen(path) - 1] != '/';
}

static unsigned slot_id(const char *name) {
    if (strspn(name, "0123456789ABCDEF") != 8 ||
        (strcmp(name + 8, ".INF") && strcmp(name + 8, ".DEL"))) return 0;
    return (unsigned)strtoul(name, NULL, 16);
}

static void slot(Bin *bin, unsigned id) {
    char name[13];
    snprintf(name, sizeof(name), "%08X.INF", id);
    browser_join_path(bin->info, sizeof(bin->info), bin->root, name);
    strcpy(name + 8, ".DEL");
    browser_join_path(bin->payload, sizeof(bin->payload), bin->root, name);
}

static bool lookup(Bin *bin) {
    Record *record = &bin->record;
    FILE *file = fopen(bin->info, "rb");
    if (!file) return false;
    size_t size = fread(record, 1, sizeof(*record), file);
    bool ok = !ferror(file) && fgetc(file) == EOF && feof(file);
    if (fclose(file) || !ok || size <= offsetof(Record, original) ||
        memcmp(record->tag, marker, sizeof(marker)) ||
        memcmp(record->payload, strrchr(bin->payload, '/') + 1, sizeof(record->payload))) return false;
    size -= offsetof(Record, original);
    if (memchr(record->original, 0, size) != record->original + size - 1 ||
        !valid(bin, record->original)) return false;
    struct stat status;
    return !stat(bin->payload, &status) &&
           ((record->type == 'D' && S_ISDIR(status.st_mode)) ||
            (record->type == 'F' && S_ISREG(status.st_mode)));
}

static bool put(Bin *bin, const char *path) {
    Record *record = &bin->record;
    size_t n = strlen(path);
    if (!n || n >= sizeof(record->original)) { nconfig_error("Invalid path"); return false; }
    strcpy(record->original, path);
    if (path[n - 1] == '/') record->original[n - 1] = '\0';
    if (!valid(bin, record->original)) { nconfig_error("Protected path"); return false; }
    struct stat st;
    if (stat(record->original, &st)) { nconfig_error("Cannot read path"); return false; }
    if (!S_ISDIR(st.st_mode) && !S_ISREG(st.st_mode)) {
        nconfig_error("Not a file or directory");
        return false;
    }
    if (!nconfig_confirm(title(), record->original, L("Move to bin", "移入回收站", "Mettre à la corbeille"))) return false;
    char error[FILENAME_MAX + 160];
    if (!files_mkdirs(bin->root, error, sizeof(error))) { nconfig_error(error); return false; }
    FileList list;
    if (!files_list(bin->root, &list)) { nconfig_error("Cannot read directory"); return false; }
    unsigned last = 0;
    for (size_t i = 0; i < list.count; ++i) {
        unsigned id = slot_id(list.items[i].name);
        if (id > last) last = id;
    }
    files_free(&list);
    if (last == UINT32_MAX) { nconfig_error("Too many files"); return false; }
    slot(bin, last + 1);
    memcpy(record->tag, marker, sizeof(marker));
    strcpy(record->payload, strrchr(bin->payload, '/') + 1);
    record->type = S_ISDIR(st.st_mode) ? 'D' : 'F';
    /* The SDK reverses the O_EXCL test. Reserve the record via REL and
       close it before moving the only copy of the user's data. */
    int fd = resident_open(bin->info, O_WRONLY | O_CREAT | O_EXCL, 0666);
    if (fd < 0) { nconfig_error("Cannot write file"); return false; }
    unsigned size = offsetof(Record, original) + strlen(record->original) + 1;
    int written = resident_write(fd, record, size);
    if (resident_close(fd) || written != (int)size) {
        resident_remove(bin->info);
        nconfig_error("Cannot write file");
        return false;
    }
    if (!resident_rename(record->original, bin->payload)) return true;
    resident_remove(bin->info);
    ui_message(title(), L("Could not move this item to the bin.", "无法将此项移入回收站。",
                          "Impossible de mettre cet élément à la corbeille."));
    return false;
}

static bool restore(Bin *bin, char *error, size_t capacity) {
    const char *path = bin->record.original;
    bool exists;
    if (!files_exists(path, &exists, error, capacity)) { nconfig_error(error); return false; }
    if (exists) { nconfig_error("Destination exists"); return false; }
    char parent[FILENAME_MAX];
    strcpy(parent, path);
    browser_parent_directory(parent, bin->documents);
    if (!files_mkdirs(parent, error, capacity)) { nconfig_error(error); return false; }
    /* The bin remains accessible from nConfig without the resident browser. */
    if (!rename(bin->payload, path)) return true;
    if (errno == EEXIST) nconfig_error("Destination exists");
    else ui_message(title(), L("Could not restore this item.", "无法恢复此项。",
                               "Impossible de restaurer cet élément."));
    return false;
}

static void label(const Bin *bin, unsigned id, char *text, size_t capacity) {
    const char *relative = bin->record.original + strlen(bin->documents) + 1;
    snprintf(text, capacity, "[%u] %s%s", id, relative, bin->record.type == 'D' ? "/" : "");
}

static bool act(UiCanvas *canvas, Bin *bin, unsigned id, const char *item) {
    const char *actions[] = {L("Restore", "恢复", "Restaurer"),
                             L("Permanently delete", "永久删除", "Supprimer définitivement")};
    int choice = ui_menu(canvas, item, actions, 2, 0);
    if (choice < 0) return false;
    char text[FILENAME_MAX + 160];
    snprintf(text, sizeof(text), "%s\n%s", choice ?
        L("Permanently delete this item and all its contents?", "永久删除此项及其全部内容？",
          "Supprimer définitivement cet élément et tout son contenu ?") :
        L("Restore to the original location?", "恢复到原位置？", "Restaurer à l’emplacement d’origine ?"), item);
    if (!nconfig_confirm(title(), text, choice ? L("Delete", "删除", "Supprimer") : actions[0])) return false;
    slot(bin, id);
    if (!lookup(bin)) { nconfig_error("Missing source"); return false; }
    label(bin, id, text, sizeof(text));
    if (strcmp(item, text)) { nconfig_error("Missing source"); return false; }
    if (choice) {
        if (!files_delete(bin->payload, text, sizeof(text))) { nconfig_error(text); return false; }
    } else if (!restore(bin, text, sizeof(text))) return false;
    if (remove(bin->info)) nconfig_error("Cannot clear recovery file");
    return true;
}

static bool browse(UiCanvas *canvas, Bin *bin) {
    FileList list = {0};
    bool exists;
    char text[FILENAME_MAX + 160];
    if (!files_exists(bin->root, &exists, text, sizeof(text))) { nconfig_error(text); return false; }
    if (exists && !files_list(bin->root, &list)) { nconfig_error("Cannot read directory"); return false; }
    unsigned *ids = list.count ? malloc(list.count * sizeof(*ids)) : NULL;
    char **items = list.count ? malloc(list.count * sizeof(*items)) : NULL;
    bool ok = !list.count || (ids && items);
    unsigned count = 0;
    for (size_t i = list.count; ok && i; --i) {
        const FileItem *entry = &list.items[i - 1];
        unsigned id = slot_id(entry->name);
        if (!id || entry->is_directory || strcmp(entry->name + 8, ".INF")) continue;
        slot(bin, id);
        if (!lookup(bin)) continue;
        label(bin, id, text, sizeof(text));
        ids[count] = id;
        items[count] = strdup(text);
        if (items[count]) ++count;
        else ok = false;
    }
    files_free(&list);
    if (!ok) nconfig_error("Out of memory");
    else if (!count) ui_message(title(), L("The bin is empty.", "回收站为空。", "La corbeille est vide."));

    bool changed = false;
    unsigned selected = 0;
    while (ok && count) {
        int choice = ui_menu(canvas, title(), (const char *const *)items, count, selected);
        if (choice < 0) break;
        selected = choice;
        if (!act(canvas, bin, ids[selected], items[selected])) continue;
        changed = true;
        free(items[selected]);
        --count;
        memmove(items + selected, items + selected + 1, (count - selected) * sizeof(*items));
        memmove(ids + selected, ids + selected + 1, (count - selected) * sizeof(*ids));
    }
    for (unsigned i = 0; i < count; ++i) free(items[i]);
    free(items);
    free(ids);
    return changed;
}

static bool run(UiCanvas *canvas, const char *path) {
    Bin *bin = malloc(sizeof(*bin));
    if (!bin) { nconfig_error("Out of memory"); return false; }
    bin->documents = config_documents(get_documents_dir());
    bool changed = false;
    if (!bin->documents || !browser_join_path(bin->root, sizeof(bin->root) - sizeof("00000000.INF"),
                                              bin->documents, NCONFIG_TRASH_DIR))
        nconfig_error("Invalid documents path");
    else changed = path ? put(bin, path) : browse(canvas, bin);
    free(bin);
    return changed;
}

bool recycle_tools(const char *path) {
    if (path) return run(NULL, path);
    UiCanvas canvas;
    if (!ui_canvas_open(&canvas)) { nconfig_error("Out of memory"); return false; }
    bool changed = run(&canvas, NULL);
    ui_canvas_close(&canvas);
    return changed;
}

void recycle_page(UiCanvas *canvas) {
    unsigned selected = 0;
    for (;;) {
        bool on = documents_recycle_enabled();
        const char *items[] = {
            on ? L("Status: On", "状态：开启", "État : actif") : L("Status: Off", "状态：关闭", "État : inactif"),
            on ? L("Turn off", "关闭", "Désactiver") : L("Turn on", "开启", "Activer"),
            L("Open recycle bin", "打开回收站", "Ouvrir la corbeille"),
            L("Back", "返回", "Retour")
        };
        int choice = ui_menu(canvas, title(), items, 4, selected);
        if (choice < 0 || choice == 3) return;
        selected = choice;
        if (!choice) ui_message(title(), L(
            "With My Documents enhancements on, Del and Edit > Delete move one item to the bin. Delete All and other apps are not affected.",
            "启用“我的文档”增强后，Del 和“编辑 > 删除”可将单个项目移入回收站。“全部删除”和其他程序不受影响。",
            "Avec les améliorations de Mes classeurs, Suppr et Édition > Supprimer mettent un élément à la corbeille. Sans effet sur Tout supprimer et les autres applications."));
        else if (choice == 1) {
            const char *error;
            if (!documents_set_recycle(!on, &error)) nconfig_error(error);
        } else if (run(canvas, NULL)) refresh_docbrowser(0x1b5a);
    }
}
