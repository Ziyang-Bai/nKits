#include "open_file.h"
#include "browser.h"
#include "config.h"
#include "config_path.h"
#include "files.h"
#include "resident.h"

#include <libndls.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

typedef struct {
    char directory[FILENAME_MAX], path[FILENAME_MAX], program[FILENAME_MAX];
    size_t prefix;
} Search;

/* Keep only the best match so far. file_each limits each directory to 100 entries. */
static size_t find_file(Search *search, const char *const *names, size_t best) {
    FileList list;
    char *directory = search->directory;
    if (!files_list(directory, &list)) return best;
    size_t length = strlen(directory);
    for (size_t i = 0; best && i < list.count; ++i) {
        const FileItem *item = &list.items[i];
        if (item->is_directory) {
            if (!browser_join_path(directory + length, FILENAME_MAX - length, "/", item->name)) continue;
            if (strcmp(directory + search->prefix, NCONFIG_TRASH_DIR))
                best = find_file(search, names, best);
            directory[length] = '\0';
        } else {
            for (size_t j = 0; j < best; ++j) {
                if (!strcmp(item->name, names[j]) &&
                    browser_join_path(search->path, sizeof(search->path), directory, item->name)) {
                    best = j;
                    break;
                }
            }
        }
    }
    files_free(&list);
    return best;
}

static bool association(Search *search, const char *ext) {
    const char *name = "ndless.cfg.tns", *value;
    size_t length;
    if (!config_extension_valid(ext) || find_file(search, &name, 1)) return false;
    Config *cfg = malloc(sizeof(*cfg));
    if (!cfg) return false;
    char key[13] = "ext.";
    strcpy(key + 4, ext);
    bool ok = config_load(cfg, search->path) && !cfg->readonly &&
              config_get(cfg, key, &value, &length) && length <= sizeof(search->program) - sizeof(".tns");
    if (ok) {
        memcpy(search->program, value, length);
        search->program[length] = '\0';
        ok = config_program_valid(search->program);
        if (ok) strcpy(search->program + length, ".tns");
    }
    config_free(cfg);
    free(cfg);
    return ok;
}

bool program_file(const char *path) {
    char header[4];
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    bool valid = fread(header, sizeof(header), 1, file) == 1 && program_signature(header);
    return !fclose(file) && valid;
}

static bool run(const char *program, const char *path) {
    if (!program_file(program)) return false;

    /* 0xDEAD is a load failure. 0xBEEF suppresses the OS dialog; other values are exit codes. */
    ResidentLoader execute = resident_document_loader();
    if (!execute) return false;
    if (!path || !*path) return execute(program, 0, NULL) != 0xDEAD;
    char argument[FILENAME_MAX], *args[] = {argument};
    strcpy(argument, path);
    return execute(program, 1, args) != 0xDEAD;
}

static bool launch(const char *program, const char *path) {
    const char *root = config_documents(get_documents_dir());
    size_t length = root ? strlen(root) : 0;
    if (!length || length >= FILENAME_MAX) return false;
    if (path && *path && (strpbrk(path, "\\:") || !files_within(path, root))) return false;
    if (program) {
        const char *dot = strrchr(program, '.');
        if (!dot || strcasecmp(dot, ".tns") || strpbrk(program, "\\:")) return false;
        if (*program == '/') return files_within(program, root) && run(program, path);
        if (strchr(program, '/')) return false;
    }

    const char *names[3];
    size_t count = 0;
    Search *search = malloc(sizeof(*search));
    if (!search) return false;
    if (root[length - 1] == '/') --length;
    memcpy(search->directory, root, length);
    search->directory[length] = '\0';
    search->prefix = length + 1;
    if (program) names[count++] = program;
    else {
        const char *dot = strrchr(strrchr(path, '/') + 1, '.');
        const char *ext = dot ? dot + 1 : "";
        bool text = !strcasecmp(ext, "txt") || !strcasecmp(ext, "cfg");
        const char *editors[] = {text ? "nedit.tns" : "nhex.tns", text ? "nhex.tns" : "nedit.tns"};
        if (association(search, ext)) names[count++] = search->program;
        for (size_t i = 0; i < 2; ++i) {
            if (!count || strcmp(names[0], editors[i])) names[count++] = editors[i];
        }
    }
    bool handled = false;
    for (size_t i = 0; i < count; ++i) {
        i += find_file(search, names + i, count - i);
        if (i == count) break;
        if (run(search->path, path)) {
            handled = true;
            break;
        }
    }
    free(search);
    return handled;
}

bool open_program(const char *program, const char *path) {
    return program && *program && launch(program, path);
}

bool open_file(const char *path) {
    if (!path || path[0] != '/') return false;
    const char *name = strrchr(path, '/') + 1;
    size_t length = strlen(name);
    /* The OS handles .tns documents and the Ndless loader handles double suffixes. */
    if (!length || (length > 4 && !strcmp(name + length - 4, ".tns"))) return false;
    return launch(NULL, path);
}
