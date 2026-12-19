#include "file_tools.h"
#include "files.h"
#include "listing.h"
#include "open_file.h"
#include "ui.h"
#include "../../common/browser.h"
#include "../../common/config_path.h"
#include "../../common/resident.h"
#include "../../common/ui.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#define L(en, zh, fr) ui_text(en, zh, fr)

typedef struct {
    const char *keyword, *suffix;
    size_t keyword_length, suffix_length, prefix;
    char **items;
    size_t count, capacity;
} Results;

static int menu(const char *heading, const char *const *items, unsigned count, unsigned selected) {
    UiCanvas canvas;
    if (!ui_canvas_open(&canvas)) {
        nconfig_error("Out of memory");
        return -1;
    }
    int choice = ui_menu(&canvas, heading, items, count, selected);
    ui_canvas_close(&canvas);
    return choice;
}

static void open_with(const char *path, QuickLaunch *launch) {
    const char *items[] = {
        L("Default", "默认", "Par défaut"), "nEdit", "nHex", "nTexts", "nSee",
        L("Choose another program...", "选择其他程序…", "Autre programme…")
    };
    const char *programs[] = {"", "nedit.tns", "nhex.tns", "nTexts.tns", "nsee.tns"};
    int choice = menu(L("Open with", "打开方式", "Ouvrir avec"), items, sizeof(items) / sizeof(*items), 0);
    if (choice < 0) return;
    if (choice == 5) {
        char program[FILENAME_MAX];
        if (!nconfig_pick_file(program)) return;
        const char *dot = strrchr(program, '.');
        if (!dot || strcasecmp(dot, ".tns") || !program_file(program)) {
            nconfig_error(L("Choose an Ndless program.", "请选择 Ndless 程序。", "Choisissez un programme Ndless."));
            return;
        }
        strcpy(launch->program, program);
    } else strcpy(launch->program, programs[choice]);
    strcpy(launch->path, path);
}

static const char *file_type(const char *path) {
    unsigned char header[256];
    FILE *file = fopen(path, "rb");
    if (!file) return NULL;
    size_t n = fread(header, 1, sizeof(header), file);
    bool failed = ferror(file);
    if (fclose(file) || failed) return NULL;
    if (!n) return L("Empty file", "空文件", "Fichier vide");
    if (n >= 4 && program_signature((const char *)header))
        return L("Ndless program", "Ndless 程序", "Programme Ndless");
    if (n >= 6 && !memcmp(header, "*TIMLP", 6))
        return L("TI-Nspire document", "TI-Nspire 文档", "Classeur TI-Nspire");
    if (n >= 8 && !memcmp(header, "\x89PNG\r\n\x1a\n", 8)) return "PNG";
    if (n >= 3 && !memcmp(header, "\xff\xd8\xff", 3)) return "JPEG";
    if (n >= 14 && !memcmp(header, "BM", 2)) return "BMP";
    if (n >= 2 && ((header[0] == 0xff && header[1] == 0xfe) ||
                   (header[0] == 0xfe && header[1] == 0xff))) return "UTF-16";
    for (size_t i = 0; i < n; ++i)
        if (header[i] < 32 && header[i] != '\t' && header[i] != '\r' && header[i] != '\n')
            return L("Binary file", "二进制文件", "Fichier binaire");
    return L("Text file", "文本文件", "Fichier texte");
}

static bool has_suffix(const char *name, size_t length, const Results *result) {
    size_t n = result->suffix_length;
    return length > n && name[length - n - 1] == '.' && !strncasecmp(name + length - n, result->suffix, n);
}

static bool matches(const Results *result, const char *name) {
    size_t length = strlen(name);
    /* Match both the actual suffix and the association in e.g. note.txt.tns. */
    if (result->suffix_length && !has_suffix(name, length, result) &&
        (length <= 4 || strcasecmp(name + length - 4, ".tns") || !has_suffix(name, length - 4, result)))
        return false;
    if (!result->keyword_length) return true;
    for (size_t i = 0; i + result->keyword_length <= length; ++i)
        if (!strncasecmp(name + i, result->keyword, result->keyword_length)) return true;
    return false;
}

static bool add_result(Results *result, const char *path) {
    if (result->count == result->capacity) {
        size_t next = result->capacity ? result->capacity * 2 : 16;
        if (next > (size_t)-1 / sizeof(*result->items)) return false;
        char **items = realloc(result->items, next * sizeof(*items));
        if (!items) return false;
        result->items = items;
        result->capacity = next;
    }
    char *item = strdup(path + result->prefix);
    if (!item) return false;
    result->items[result->count++] = item;
    return true;
}

static const char *scan(char *path, Results *result, unsigned long *bytes) {
    FileList list;
    if (!files_list(path, &list)) return "Cannot read directory";
    size_t length = strlen(path);
    const char *error = NULL;
    for (size_t i = 0; !error && i < list.count; ++i) {
        const FileItem *item = &list.items[i];
        if (!item->is_directory && result && !matches(result, item->name)) continue;
        if (!browser_join_path(path + length, FILENAME_MAX - length, "/", item->name)) {
            error = "Path too long";
            break;
        }
        if (result && listing_hidden(path)) {
            path[length] = '\0';
            continue;
        }
        if (item->is_directory) error = scan(path, result, bytes);
        else if (result) {
            if (!add_result(result, path)) error = "Out of memory";
        } else {
            struct stat st;
            if (stat(path, &st) || st.st_size < 0 || (unsigned long)st.st_size > ULONG_MAX - *bytes)
                error = "Cannot read file";
            else *bytes += (unsigned long)st.st_size;
        }
        path[length] = '\0';
    }
    files_free(&list);
    return error;
}

static void properties(const char *path) {
    struct stat st;
    if (stat(path, &st)) { nconfig_error("Cannot read path"); return; }
    const char *type;
    unsigned long bytes;
    char text[FILENAME_MAX + 128];
    if (S_ISDIR(st.st_mode)) {
        type = L("Folder (all files)", "文件夹（含子目录）", "Dossier (tous les fichiers)");
        bytes = 0;
        strcpy(text, path);
        size_t length = strlen(text);
        if (text[length - 1] == '/') text[length - 1] = '\0';
        const char *error = scan(text, NULL, &bytes);
        if (error) { nconfig_error(error); return; }
    } else {
        type = file_type(path);
        if (!type || st.st_size < 0) { nconfig_error("Cannot read file"); return; }
        bytes = (unsigned long)st.st_size;
    }
    snprintf(text, sizeof(text), L("%s\n%lu bytes\n%s", "%s\n%lu 字节\n%s", "%s\n%lu octets\n%s"),
             type, bytes, path);
    ui_message(L("Properties", "属性", "Propriétés"), text);
}

static void select_result(const Results *result, const char *directory, QuickLaunch *launch) {
    const char *items[] = {L("Open", "打开", "Ouvrir"), L("Open with", "打开方式", "Ouvrir avec"),
                           L("Properties", "属性", "Propriétés")};
    unsigned selected = 0;
    while (!launch->path[0]) {
        int choice = menu(L("Search results", "搜索结果", "Résultats"),
                          (const char *const *)result->items, result->count, selected);
        if (choice < 0) break;
        selected = choice;
        char path[FILENAME_MAX];
        if (!browser_join_path(path, sizeof(path), directory, result->items[selected])) {
            nconfig_error("Path too long");
            break;
        }
        unsigned action = 0;
        while (!launch->path[0]) {
            choice = menu(strrchr(path, '/') + 1, items, 3, action);
            if (choice < 0) break;
            action = choice;
            if (!action) strcpy(launch->path, path);
            else if (action == 1) open_with(path, launch);
            else properties(path);
        }
    }
}

static void search(const char *directory, const char *root, QuickLaunch *launch) {
    char keyword[FILENAME_MAX] = "", suffix[FILENAME_MAX] = "", path[FILENAME_MAX];
    int all = 1;
    UiField fields[] = {
        {.label = L("Name contains", "名称包含", "Nom contenant"), .type = UI_FIELD_TEXT,
         .text = keyword, .capacity = sizeof(keyword)},
        {.label = L("Extension (e.g. txt)", "后缀（如 txt）", "Extension (ex. txt)"), .type = UI_FIELD_TEXT,
         .text = suffix, .capacity = sizeof(suffix)},
        {.label = directory, .type = UI_FIELD_LABEL},
        {.label = L("All documents", "全部文档", "Tous les classeurs"), .type = UI_FIELD_CHECK, .value = &all}
    };
    while (!launch->path[0] && ui_form(L("Find files", "搜索文件", "Rechercher des fichiers"), fields,
                                      !strcmp(directory, root) ? 3 : 4)) {
        const char *ext = suffix + (suffix[0] == '.');
        strcpy(path, all ? root : directory);
        Results result = {.keyword = keyword, .keyword_length = strlen(keyword),
                          .suffix = ext, .suffix_length = strlen(ext), .prefix = strlen(path) + 1};
        const char *error = scan(path, &result, NULL);
        if (error) nconfig_error(error);
        else if (!result.count) ui_message("nConfig", L("No matches", "未找到文件", "Aucun résultat"));
        else select_result(&result, path, launch);
        for (size_t i = 0; i < result.count; ++i) free(result.items[i]);
        free(result.items);
    }
}

static bool create_file(const char *path, unsigned size) {
    /* The SDK's _open reverses the O_EXCL existence check. Use the REL entry directly. */
    int fd = resident_open(path, O_WRONLY | O_CREAT | O_EXCL, 0666);
    if (fd < 0) {
        nconfig_error(resident_errno() == EEXIST ? "Destination exists" : "Cannot write file");
        return false;
    }
    static const char zeros[1024];
    while (size) {
        unsigned chunk = size < sizeof(zeros) ? size : sizeof(zeros);
        if (resident_write(fd, zeros, chunk) != (int)chunk) break;
        size -= chunk;
    }
    if (!resident_close(fd) && !size) return true;
    nconfig_error(resident_remove(path) ? "Save failed; incomplete file remains" : "Cannot write file");
    return false;
}

static void create(const char *directory, QuickLaunch *launch) {
    const char *items[] = {L("Text file", "文本文件", "Fichier texte"),
                           L("Binary file", "二进制文件", "Fichier binaire")};
    unsigned selected = 0;
    for (;;) {
        int choice = menu(L("New file", "新建文件", "Nouveau fichier"), items, 2, selected);
        if (choice < 0) return;
        selected = choice;
        int size = 0;
        char name[FILENAME_MAX], path[FILENAME_MAX];
        strcpy(name, selected ? "new.bin" : "new.txt");
        UiField fields[] = {
            {.label = L("File name", "文件名", "Nom du fichier"), .type = UI_FIELD_TEXT,
             .text = name, .capacity = sizeof(name)},
            {.label = directory, .type = UI_FIELD_LABEL},
            {.label = L("Size in bytes", "大小（字节）", "Taille en octets"), .type = UI_FIELD_NUMBER,
             .value = &size, .min = 0, .max = INT_MAX, .step = 1}
        };
        while (ui_form(L("Create and edit", "创建并编辑", "Créer et modifier"), fields, selected ? 3 : 2)) {
            size_t n = strlen(name);
            if (!n || name[0] == ' ' || name[n - 1] == ' ' || name[n - 1] == '.' ||
                strpbrk(name, "/\\:*?\"<>|\r\n\t")) {
                ui_message("nConfig", L("Invalid file name", "文件名无效", "Nom de fichier invalide"));
                continue;
            }
            if (!browser_join_path(path, sizeof(path), directory, name)) {
                nconfig_error("Path too long");
                continue;
            }
            if (!create_file(path, size)) continue;
            strcpy(launch->path, path);
            strcpy(launch->program, selected ? "nhex.tns" : "nedit.tns");
            return;
        }
    }
}

void file_tools(enum FileAction action, const char *path, QuickLaunch *launch) {
    launch->path[0] = launch->program[0] = '\0';
    if (action == FILE_VIEW) {
        UiCanvas canvas;
        if (!ui_canvas_open(&canvas)) { nconfig_error("Out of memory"); return; }
        listing_page(&canvas);
        ui_canvas_close(&canvas);
        return;
    }
    if (action == FILE_RECENT || action == FILE_LAUNCHER) {
        quick_menu(action == FILE_LAUNCHER, launch);
        return;
    }
    const char *root = config_documents(get_documents_dir());
    if (!root || !path || strpbrk(path, "\\:") || !files_within(path, root)) {
        nconfig_error("Invalid path");
        return;
    }
    if (action == FILE_HIDE) {
        listing_toggle(path);
        return;
    }
    if (action == FILE_PROPERTIES) {
        properties(path);
        return;
    }
    struct stat st;
    if (stat(path, &st)) { nconfig_error("Cannot read path"); return; }
    if (action == FILE_SEARCH || action == FILE_CREATE || action == FILE_FOLDERS) {
        char folder[FILENAME_MAX];
        strcpy(folder, path);
        size_t length = strlen(folder);
        if (folder[length - 1] == '/') folder[length - 1] = '\0';
        if (!S_ISDIR(st.st_mode)) browser_parent_directory(folder, root);
        if (action == FILE_SEARCH) search(folder, root, launch);
        else if (action == FILE_FOLDERS) quick_folders(folder, launch);
        else create(folder, launch);
    } else if (!S_ISREG(st.st_mode)) nconfig_error("Not a file");
    else if (action == FILE_OPEN_WITH) open_with(path, launch);
    else if (action == FILE_PIN) {
        const char *error;
        if (!quick_pin(path, false, &error)) nconfig_error(error);
        else ui_message("nConfig", L("File pinned", "已固定文件", "Fichier épinglé"));
    }
}
