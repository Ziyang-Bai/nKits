#include "recent.h"
#include "open_file.h"
#include "settings.h"
#include "common/browser.h"
#include "common/resident.h"
#include "resident_build.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define RECENT_ID 0x6e435243u
#define RECENT_KEY "recent_programs"
#define JUMP 0xe51ff004u
#define RECENT_COUNT 5

extern uint32_t recent_gate[];

typedef struct {
    unsigned count;
    const char *paths[RECENT_COUNT];
} List;

/* CX II 6.4.0.74: unsupported-format return, refresh_docbrowser's open
   return, and Home's own relative-path list and mutators. */
typedef struct {
    uint32_t marker;
    volatile uint32_t *entry;
    uintptr_t opened;
    const List *list;
    int (*add)(const char *);
    void (*remove)(const char *);
} Platform;

static const Platform platforms[] = {
    {0x1042aee0, (void *)0x100281ac, 0x10338158, (void *)0x113d0ef0,
        (void *)0x1005b668, (void *)0x1005b4dc},
    {0x10429ec0, (void *)0x1002809c, 0x10337138, (void *)0x113676f0,
        (void *)0x1005ba28, (void *)0x1005b89c}
};

typedef struct {
    const Platform *os;
    uint32_t target;
    bool enabled;
    char added[RECENT_COUNT][256];
} Recent;

static Recent storage, *state;
static bool retained;

static bool program(const char *relative) {
    const char *root = get_documents_dir();
    char path[FILENAME_MAX], header[4];
    if (!root[1] || !browser_join_path(path, sizeof(path), root, relative)) return false;
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    bool valid = fread(header, sizeof(header), 1, file) == 1 && program_signature(header);
    fclose(file);
    return valid;
}

static bool listed(const List *list, const char *path) {
    for (unsigned i = 0; i < list->count; ++i)
        if (!strcmp(list->paths[i], path)) return true;
    return false;
}

/* Both My Documents and Home > Recent use command 0x1b59. Let the OS
   and Ndless finish the entire open, including save prompts and errors.
   The caller's 256-byte path is plh_hook_44's saved_sp + 0x784. */
void recent_record(uintptr_t caller, const uint32_t *frame) {
    const Platform *os = storage.os;
    if (caller != (uintptr_t)os->entry + 0x390 || frame[0x134 / 4] != os->opened ||
        !resident_documents_allowed()) return;
    const char *path = (const char *)frame + 12;
    if (!program(path)) return;

    /* The native add checks existence by switching to the documents root. */
    char cwd[FILENAME_MAX];
    if (!getcwd(cwd, sizeof(cwd))) return;
    int added = os->add(path);
    chdir(cwd);
    if (!added) return;

    /* Home owns and frees its strings. Remember only our additions, reusing
       slots as ordinary documents and other programs evict older entries. */
    for (unsigned i = 0; i < RECENT_COUNT; ++i)
        if (!strcmp(storage.added[i], path)) return;
    for (unsigned i = 0; i < RECENT_COUNT; ++i) {
        if (*storage.added[i] && listed(os->list, storage.added[i])) continue;
        strcpy(storage.added[i], path);
        break;
    }
}

static void clear_programs(void) {
    const Platform *os = state->os;
    for (unsigned i = 0; i < RECENT_COUNT; ++i) {
        char *path = state->added[i];
        if (*path && listed(os->list, path) && program(path)) os->remove(path);
        *path = 0;
    }
}

static bool supported(const Platform *os) {
    const volatile uint32_t *entry = os->entry;
    const uint32_t *add = (const uint32_t *)os->add, *remove = (const uint32_t *)os->remove;
    return entry[-0x114 / 4] == 0xe92d41f0 && entry[-0x10c / 4] == 0xe24dde72 &&
           entry[-0x104 / 4] == 0xe24dd008 && entry[-0x100 / 4] == 0xe2507000 &&
           entry[-0x44 / 4] == 0xe28d7008 && entry[2] == 0xe1510002 &&
           entry[0x30 / 4] == JUMP && entry[0xa0 / 4] == 0xe28d7008 &&
           entry[0x2bc / 4] == 0xe92d41f0 && entry[0x2c4 / 4] == 0xe24dde12 &&
           entry[0x2e8 / 4] == 0xe28d400c && entry[0x38c / 4] == 0xebfffed6 &&
           add[0] == 0xe92d4070 && add[1] == 0xe2506000 && add[0x12c / 4] == 0xe3530004 &&
           add[0x1d8 / 4] == (uintptr_t)os->list && remove[0] == 0xe92d4038 &&
           remove[1] == 0xebffffbc;
}

static bool apply(bool enabled, const char **error) {
    if (!state) {
        if (!enabled) return true;
        uint32_t marker = *(volatile uint32_t *)0x10000020;
        const Platform *os = NULL;
        for (unsigned i = 0; i < sizeof(platforms) / sizeof(platforms[0]); ++i)
            if (platforms[i].marker == marker) os = &platforms[i];
        if (!os || !supported(os)) {
            *error = "Recent programs unsupported";
            return false;
        }
        recent_gate[0] = (uintptr_t)(os->entry + 2);
        storage.os = os;
        storage.target = (uintptr_t)(recent_gate + 1);
        bool fresh;
        state = resident_install(RECENT_ID, NKITS_BUILD_ID, &storage, sizeof(storage),
                                 NULL, NULL, &fresh, error);
        if (!state) return false;
        retained |= fresh;
    }
    volatile uint32_t *entry = state->os->entry;
    unsigned mask = resident_lock();
    if (entry[0] != (state->enabled ? JUMP : 0xe59d1724u) ||
        entry[1] != (state->enabled ? state->target : 0xe5942000u)) {
        resident_unlock(mask);
        *error = "Recent programs changed; restart calculator";
        return false;
    }
    if (enabled != state->enabled) {
        entry[1] = enabled ? state->target : 0xe5942000u;
        entry[0] = enabled ? JUMP : 0xe59d1724u;
        clear_cache();
        state->enabled = enabled;
    }
    resident_unlock(mask);
    return true;
}

bool recent_init(const char **error) {
    *error = NULL;
    bool enabled = false;
    if (!settings_flag(RECENT_KEY, &enabled, false, error)) return false;
    if (!enabled) return true;
    state = resident_find(RECENT_ID, NKITS_BUILD_ID, sizeof(storage), error);
    return !*error && apply(true, error);
}

bool recent_enabled(void) {
    return state && state->enabled;
}

bool recent_retained(void) {
    return retained;
}

bool recent_set_enabled(bool enabled, const char **error) {
    *error = NULL;
    bool previous = recent_enabled();
    if (!apply(enabled, error)) return false;
    if (!settings_flag(RECENT_KEY, &enabled, true, error)) {
        apply(previous, error);
        return false;
    }
    if (previous && !enabled) clear_programs();
    return true;
}
