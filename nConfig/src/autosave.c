#include "autosave.h"
#include "settings.h"
#include "ui.h"
#include "common/resident.h"
#include "resident_build.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>

#define AUTOSAVE_ID 0x6e434153u
#define NAME_KEY "auto_name"
#define SAVE_KEY "autosave_minutes"
#define ROOT "/documents/"
#define JUMP 0xe51ff004u
#define L(en, zh, fr) ui_text(en, zh, fr)

/* CX II 6.4.0.74: Save As default-name builder, event loop, File command dispatcher. */
typedef struct {
    uint32_t marker;
    volatile uint32_t *name;
    const uint32_t *loop, *command;
} Platform;

static const Platform platforms[] = {
    {0x1042aee0, (void *)0x102f3898, (void *)0x10300780, (void *)0x10337b7c},
    {0x10429ec0, (void *)0x102f2d70, (void *)0x102ff9b0, (void *)0x10336b5c}
};

typedef struct {
    const Platform *os;
    uint32_t original[5], target;
    int (*format)(char *, size_t, const char *, ...);
    uint32_t (*checksum)(uint32_t, const void *, unsigned);
    void (*command)(int);
    const char *root;
    bool naming;
    unsigned minutes;
    uint32_t document, crc, since, wake;
    bool dirty;
    char path[256];
} Autosave;

static Autosave storage, *state;
static bool retained;

static const uint32_t *editor(const Autosave *save) {
    const uint32_t *pcl = *(const uint32_t **)(uintptr_t)save->os->command[0x630 / 4];
    if (!pcl || !pcl[1] || pcl[0x66c / 4] || pcl[0x694 / 4] || pcl[0x698 / 4] ||
        strcmp(save->root, ROOT) || !resident_documents_allowed()) return NULL;
    const uint32_t *views = (const uint32_t *)(uintptr_t)pcl[0x6e4 / 4];
    return views && (views[7] & 255) == 1 && views[1] ? pcl : NULL;
}

static bool suggest(Autosave *save, const char *folder, char *name) {
    char path[256];
    for (unsigned i = 1; i <= 9999; ++i) {
        int n = save->format(path, sizeof(path), "%s%sDoc%03u.tns", save->root, folder, i);
        if (n <= 0 || (size_t)n >= sizeof(path)) return false;
        int fd = resident_open(path, O_RDONLY, 0);
        if (fd < 0) {
            if (resident_errno() != ENOENT) return false;
            path[n - 4] = 0;
            strcpy(name, strrchr(path, '/') + 1);
            return true;
        }
        if (resident_close(fd)) return false;
    }
    return false;
}

/* Only fill the chooser's empty local buffer. The native dialog still owns
   folder changes, editing, collision confirmation, Save and Cancel. */
static void default_name(const char *folder, char *name, unsigned size) {
    const uint32_t *pcl = editor(&storage);
    if (pcl && !*((const char *)pcl + 0x308) && !*name &&
        suggest(&storage, folder, name)) return;
    void (*original)(const char *, char *, unsigned) = (void *)storage.original;
    original(folder, name, size);
}

/* A path can be replaced by USB even while the corresponding document is
   open. Compare with the file seen when the editor was clean. */
static bool fingerprint(const Autosave *save, const char *path, uint32_t *crc) {
    int fd = resident_open(path, O_RDONLY, 0);
    if (fd < 0) return false;
    unsigned char buf[1024];
    int n = resident_read(fd, buf, sizeof(buf));
    uint32_t value = 0;
    bool valid = n >= 6 && !memcmp(buf, "*TIMLP", 6);
    while (valid && n > 0) {
        value = save->checksum(value, buf, n);
        n = resident_read(fd, buf, sizeof(buf));
    }
    if (resident_close(fd) || !valid || n) return false;
    *crc = value;
    return true;
}

static bool tick(void *context) {
    Autosave *save = context;
    if (!save->dirty) return false;
    uint32_t now = resident_seconds();
    /* Display ticks also call us, but only the one-second timer queues work. */
    return now != save->wake && now - save->since >= save->minutes * 60;
}

static void track(Autosave *save, const uint32_t *pcl, bool idle) {
    const char *folder = (const char *)pcl + 8, *name = (const char *)pcl + 0x308;
    const uint32_t *doc = (const uint32_t *)(uintptr_t)pcl[1];
    const unsigned char *flags = (const unsigned char *)(uintptr_t)doc[0x30 / 4];
    size_t len = strlen(name), prefix = strlen(folder);
    char *relative = save->path + sizeof(ROOT) - 1;
    bool same = save->document == pcl[1] && prefix < sizeof(save->path) - sizeof(ROOT) &&
                !strncmp(relative, folder, prefix) && !strcmp(relative + prefix, name);
    if (!same) {
        save->dirty = false;
        save->document = 0;
        if (doc[4] || len <= 4 || sizeof(ROOT) + prefix + len > sizeof(save->path) ||
            strcmp(name + len - 4, ".tns") || strpbrk(name, "/\\:") ||
            (prefix && folder[prefix - 1] != '/') || strpbrk(folder, "\\:") || strstr(folder, "../"))
            return;
        memcpy(save->path, ROOT, sizeof(ROOT) - 1);
        memcpy(relative, folder, prefix);
        memcpy(relative + prefix, name, len + 1);
    }
    if (!doc[4]) {
        if (!same || save->dirty) {
            save->dirty = false;
            save->document = fingerprint(save, save->path, &save->crc) ? pcl[1] : 0;
        }
        return;
    }
    /* File > Save redirects protected documents to Save As. */
    if (!flags || (flags[0x1e] && flags[0x1d] == 1)) {
        save->dirty = false;
        return;
    }
    uint32_t now = resident_seconds();
    if (!save->dirty) {
        save->since = now;
        save->dirty = true;
        return;
    }
    if (!idle || now - save->since < save->minutes * 60) return;
    save->since = now;
    uint32_t crc;
    if (!fingerprint(save, save->path, &crc) || crc != save->crc) return;
    save->command(0x1b5c);
}

static void event(void *context, struct s_ns_event *key) {
    Autosave *save = context;
    if (!save->minutes) return;
    if (!key->type) save->wake = resident_seconds();
    /* All dialogs call get_event too. The enclosing loop keeps its handler
       at sp+0x10, exception frame at +0x18 and the event at +0x78. */
    const uint32_t *loop = save->os->loop;
    uintptr_t frame = *(const uint32_t *)(uintptr_t)loop[0x1c4 / 4];
    if (frame + 0x60 != (uintptr_t)key || *(const uint32_t *)(frame - 8) != loop[0x234 / 4]) return;
    const uint32_t *pcl = editor(save);
    if (pcl) track(save, pcl, !key->type);
}

static bool supported(const Platform *os) {
    const uint32_t *loop = os->loop, *cmd = os->command;
    return loop[0] == 0xe92d4010 && loop[0x50 / 4] == 0xe59f016c &&
           loop[0xb0 / 4] == 0xe28d4078 && loop[0xb4 / 4] == 0xe1a00004 &&
           loop[0x214 / 4] == 0xe59f3018 && loop[0x234 / 4] == (uintptr_t)(loop + 0x238 / 4) &&
           cmd[0] == 0xe92d41f0 && cmd[0x84 / 4] == 0xe59f55a4 &&
           cmd[0x94 / 4] == 0xe592e6e4 && cmd[0x98 / 4] == 0xe1dec1dc &&
           cmd[0x620 / 4] == 0x1b5d && cmd[0x62c / 4] == 0x1b5b &&
           cmd[0x630 / 4] >= 0x11000000 && cmd[0x630 / 4] < 0x14000000 &&
           loop[0x1c4 / 4] >= 0x11000000 && loop[0x1c4 / 4] < 0x14000000;
}

static bool apply(bool naming, unsigned minutes, const char **error) {
    if (!state) {
        if (!naming && !minutes) return true;
        const Platform *os = NULL;
        uint32_t marker = *(const uint32_t *)0x10000020;
        for (unsigned i = 0; i < sizeof(platforms) / sizeof(platforms[0]); ++i)
            if (marker == platforms[i].marker) os = platforms + i;
        if (!os || !supported(os)) goto unsupported;
        /* Relocate the name builder's stack guard load and resume at +8. */
        storage = (Autosave){.os = os, .target = (uintptr_t)default_name,
            .original = {0xe92d4ff0, 0xe59fb000, 0xe59ff000,
                         os->name[0x1bc / 4], (uintptr_t)(os->name + 2)},
            .root = get_documents_dir()};
        bool fresh;
        state = resident_install(AUTOSAVE_ID, NKITS_BUILD_ID, &storage, sizeof(storage),
                                 tick, event, &fresh, error);
        if (!state) return false;
        if (fresh) {
            retained = true;
            state->format = resident_native(e_snprintf);
            state->checksum = resident_native(e_crc32);
            state->command = resident_native(e_refresh_docbrowser);
        }
    }
    if (!state->format || (minutes && (!state->checksum || state->command != (void *)state->os->command)))
        goto unsupported;
    volatile uint32_t *entry = state->os->name;
    unsigned mask = resident_lock();
    if (naming != state->naming) {
        if (entry[0] != (naming ? 0xe92d4ff0u : JUMP) ||
            entry[1] != (naming ? 0xe59fb1b0u : state->target) ||
            entry[2] != 0xe24ddfc3 || entry[3] != 0xe59b3000 || entry[0x18d8 / 4] != 0xebfff9c8) {
            resident_unlock(mask);
            *error = L("Save As changed; restart calculator", "另存为已更改，请重启计算器", "Enregistrer sous modifié ; redémarrez");
            return false;
        }
        entry[1] = naming ? state->target : 0xe59fb1b0u;
        entry[0] = naming ? JUMP : 0xe92d4ff0u;
        clear_cache();
        state->naming = naming;
    }
    if (minutes != state->minutes) {
        state->dirty = false;
        state->document = 0;
        state->minutes = minutes;
    }
    resident_unlock(mask);
    return true;

unsupported:
    *error = L("Document saving unsupported", "不支持此系统的文档保存", "Enregistrement non pris en charge");
    return false;
}

bool autosave_init(const char **error) {
    *error = NULL;
    state = NULL;
    bool naming = false;
    unsigned minutes = 0;
    if (!settings_flag(NAME_KEY, &naming, false, error) ||
        !settings_number(SAVE_KEY, &minutes, false, error)) return false;
    if (minutes > 60) {
        *error = L("Autosave: enter 0–60 minutes", "自动保存：请输入 0–60 分钟", "Enregistrement : 0 à 60 min");
        return false;
    }
    uint32_t marker = *(const uint32_t *)0x10000020;
    if (marker == platforms[0].marker || marker == platforms[1].marker) {
        state = resident_find(AUTOSAVE_ID, NKITS_BUILD_ID, sizeof(storage), error);
        if (*error) return false;
    }
    return apply(naming, minutes, error);
}

bool autosave_retained(void) {
    return retained;
}

void autosave_page(UiCanvas *canvas) {
    unsigned selected = 0;
    for (;;) {
        bool naming = state && state->naming;
        unsigned minutes = state ? state->minutes : 0;
        char interval[96];
        snprintf(interval, sizeof(interval), L("Autosave: %u min", "自动保存：%u 分钟", "Enreg. auto : %u min"), minutes);
        const char *items[] = {
            naming ? L("Suggest Doc001: on", "建议名称 Doc001：开", "Proposer Doc001 : oui") :
                     L("Suggest Doc001: off", "建议名称 Doc001：关", "Proposer Doc001 : non"),
            minutes ? interval : L("Autosave: off", "自动保存：关", "Enreg. auto : non")
        };
        int choice = ui_menu(canvas, L("Naming and autosave", "自动命名与保存", "Noms et enregistrement"), items, 2, selected);
        wait_no_key_pressed();
        if (choice < 0) return;
        selected = choice;
        bool next = naming;
        unsigned value = minutes;
        if (!choice) next = !naming;
        else {
            int number = minutes;
            UiField fields[] = {
                {.label = L("Minutes (0 = off)", "分钟（0 为关闭）", "Minutes (0 = non)"),
                 .type = UI_FIELD_NUMBER, .value = &number, .min = 0, .max = 60, .step = 1},
                {.label = L("Changed named documents only", "仅保存有改动的已命名文档", "Documents nommés modifiés"), .type = UI_FIELD_LABEL},
                {.label = L("Updates the original file", "直接更新原文件", "Met à jour le fichier original"), .type = UI_FIELD_LABEL}
            };
            if (!ui_form(L("Autosave", "自动保存", "Enregistrement auto"), fields, 3)) continue;
            value = number;
        }
        const char *error = NULL;
        if (!apply(next, value, &error)) nconfig_error(error);
        else if (!(choice ? settings_number(SAVE_KEY, &value, true, &error) : settings_flag(NAME_KEY, &next, true, &error))) {
            nconfig_error(error);
            if (!apply(naming, minutes, &error)) nconfig_error(error);
        }
    }
}
