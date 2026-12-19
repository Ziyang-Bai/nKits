#include "monitor.h"
#include "settings.h"
#include "ui.h"
#include "common/resident.h"
#include "resident_build.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define L(en, zh, fr) ui_text(en, zh, fr)
#define MONITOR_ID 0x6e435354u
#define MONITOR_KEY "startup_timing"

typedef struct Sample {
    struct Sample *next;
    int result;
    char text[];
} Sample;

typedef struct {
    int (*run)(const char *, void **);
    Sample *first, *last;
    unsigned count, missed, ticks;
    bool installed;
} Monitor;

static Monitor storage;
static bool retained;

/* The OS leaves the second SP804 channel free-running at 32768 Hz. The
   first channel is reprogrammed by msleep; OS ticks stop with IRQs masked. */
static volatile const uint32_t *const timer = (void *)0x900d0020u;

typedef struct {
    uint32_t seconds;
    uint16_t counter;
} Stamp;

static Stamp stamp(void) {
    return (Stamp){resident_seconds(), timer[1]};
}

static unsigned elapsed(Stamp start, Stamp end) {
    uint16_t ticks = start.counter - end.counter;
    unsigned seconds = end.seconds - start.seconds;
    /* Each wrap adds two seconds. Pick the interval within one second of
       the RTC delta, whose endpoints are both truncated to whole seconds. */
    if (seconds && ticks >= 32768) --seconds;
    return (seconds / 2 << 16) + ticks;
}

static unsigned milliseconds(unsigned ticks) {
    return (ticks >> 15) * 1000 + (((ticks & 32767) * 1000 + 16384) >> 15);
}

static void record(const char *path, unsigned ticks, int result) {
    static const char prefix[] = "./ndless/startup/";
    if (!strncmp(path, prefix, sizeof(prefix) - 1)) path += sizeof(prefix) - 1;
    size_t size = strlen(path) + 20;
    Sample *sample = malloc(sizeof(*sample) + size);
    if (!sample) {
        ++storage.missed;
        return;
    }
    sample->next = NULL;
    sample->result = result;
    unsigned ms = milliseconds(ticks);
    if (ms) snprintf(sample->text, size, "%u ms  %s", ms, path);
    else snprintf(sample->text, size, "<1 ms  %s", path);
    if (storage.last) storage.last->next = sample;
    else storage.first = sample;
    storage.last = sample;
    ++storage.count;
    storage.ticks += ticks;
}

/* Replace only startup_file_each_cb, not the shared loader. Like Ndless,
   call ld_exec(path, NULL) once and always continue directory traversal. */
static int measure(const char *path, void *context) {
    (void)context;
    bool timing = timer[2] == 0x80;
    Stamp start = stamp();
    int result = storage.run(path, NULL);
    Stamp end = stamp();
    if (timing && timer[2] == 0x80) record(path, elapsed(start, end), result);
    else ++storage.missed;
    return 0;
}

static uint32_t *startup_callback(void) {
    if (nl_ndless_rev() != 2023) return NULL;
    uintptr_t exec = (uintptr_t)resident_document_loader();
    if (exec < 0x100009e4u || exec > 0x13fffff8u) return NULL;
    const uint32_t *entry = (const uint32_t *)exec;
    uint32_t *cb = (uint32_t *)(exec - 0x9d4);
    /* r2023: sc_nl_exec and ld_exec tail-call the same ld_exec_with_args.
       Check both wrappers and plh_startup's file_each callback literal. */
    if (entry[0] != 0xe3a03000 || entry[1] != 0xeafffbb0 ||
        cb[-4] != 0xe3a02000 || cb[-3] != 0xe1a03001 || cb[-2] != 0xe1a01002 ||
        cb[-1] != 0xeafffe27 || cb[0] != 0xe3a01000 || cb[1] != 0xe92d4010 ||
        cb[2] != 0xebfffff8 || cb[3] != 0xe3a00000 || cb[4] != 0xe8bd8010 ||
        cb[0x368 / 4] != (uintptr_t)cb || timer[2] != 0x80) return NULL;
    return cb;
}

static const char *unsupported(void) {
    return L("Startup timing requires the Ndless r2023 startup callback and timer",
             "启动计时需要 Ndless r2023 启动回调和系统计时器",
             "Le chronométrage nécessite le démarrage Ndless r2023 et le minuteur système");
}

bool monitor_init(const char **error) {
    *error = NULL;
    if (!nl_isstartup()) return true;
    bool enabled = false;
    if (!settings_flag(MONITOR_KEY, &enabled, false, error)) return false;
    if (!enabled) return true;
    Monitor *state = resident_find(MONITOR_ID, NKITS_BUILD_ID, sizeof(storage), error);
    if (*error) return false;
    if (state && state->installed) return true;
    uint32_t *callback = startup_callback();
    if (!callback) {
        *error = unsupported();
        return false;
    }
    bool fresh;
    storage.run = (void *)(callback - 4);
    state = resident_install(MONITOR_ID, NKITS_BUILD_ID, &storage, sizeof(storage),
                             NULL, NULL, &fresh, error);
    if (!state) return false;
    retained |= fresh;
    if (!fresh || !resident_publish(callback, (uint32_t *)measure, 0xe3a01000, 0xe92d4010)) {
        *error = unsupported();
        return false;
    }
    state->installed = true;
    return true;
}

bool monitor_retained(void) {
    return retained;
}

static void message(const char *title, const char *body) {
    ui_message(title, body);
    wait_no_key_pressed();
}

static void instructions(const char *title) {
    message(title, L("Enable timing and place nConfig first in ndless/startup (e.g. 00-nconfig.tns). After the next Ndless startup, open nConfig to see the load and run times of entries after it.",
                     "启用计时，将 nConfig 排在 ndless/startup 首位（如 00-nconfig.tns）。下次 Ndless 启动后，打开 nConfig 查看其后各项的加载和运行耗时。",
                     "Activez la mesure et placez nConfig en tête de ndless/startup (ex. 00-nconfig.tns). Après le prochain démarrage de Ndless, ouvrez nConfig pour voir les durées de chargement et d’exécution des entrées suivantes."));
}

void monitor_page(UiCanvas *canvas) {
    const char *title = L("Startup timing", "启动耗时统计", "Durée du démarrage");
    const char *error;
    Monitor *state = resident_find(MONITOR_ID, NKITS_BUILD_ID, sizeof(storage), &error);
    bool enabled = false;
    if (error || !settings_flag(MONITOR_KEY, &enabled, false, &error)) {
        nconfig_error(error);
        return;
    }
    unsigned count = state ? state->count : 0;
    const char **items = malloc((count + 2) * sizeof(*items));
    if (!items) {
        nconfig_error("Out of memory");
        return;
    }
    char summary[112];
    if (state && state->installed) {
        snprintf(summary, sizeof(summary), L("%u entries, %u ms, %u missed", "%u 项，共 %u ms，漏记 %u 项", "%u entrées, %u ms, %u manquées"),
                 count, milliseconds(state->ticks), state->missed);
        items[1] = summary;
        unsigned i = 2;
        for (Sample *s = state->first; s; s = s->next) items[i++] = s->text;
    } else items[1] = L("No data yet: how to measure", "暂无数据：如何计时", "Aucune donnée : mode d’emploi");
    unsigned selected = 0;
    for (;;) {
        items[0] = enabled ? L("Next startup: on", "下次启动计时：开", "Prochain démarrage : oui")
                           : L("Next startup: off", "下次启动计时：关", "Prochain démarrage : non");
        int choice = ui_menu(canvas, title, items, count + 2, selected);
        if (choice < 0) break;
        selected = choice;
        if (!choice) {
            bool next = !enabled;
            if (next && !(state && state->installed) && !startup_callback()) nconfig_error(unsupported());
            else if (!settings_flag(MONITOR_KEY, &next, true, &error)) nconfig_error(error);
            else {
                enabled = next;
                if (enabled) instructions(title);
            }
        } else if (choice == 1) instructions(title);
        else {
            Sample *sample = state->first;
            for (int i = 2; i < choice; ++i) sample = sample->next;
            char text[FILENAME_MAX + 128];
            if (sample->result == 0xdead || sample->result == 0xbeef)
                snprintf(text, sizeof(text), "%s\n%s", sample->text,
                         L("Not run (folder or load error)", "未运行（目录或加载失败）", "Non exécuté (dossier ou erreur de chargement)"));
            else snprintf(text, sizeof(text), "%s\n%s: %d", sample->text,
                          L("Return code", "返回值", "Code de retour"), sample->result);
            message(title, text);
        }
    }
    free(items);
}

static const char *module_name(uint32_t id) {
    switch (id) {
        case 0x4e434150: return "nCapture";
        case 0x4e434c4b: return "nClock";
        case 0x6e484944: return "nHide";
        case 0x6e505254: return "nProtect";
        case 0x6e555342: return "nUSB";
        case 0x6e54484d: return "ThemeEditor";
        case 0x6e494d45: return L("System Pinyin", "系统拼音", "Pinyin système");
        case 0x6e435356: return L("Save confirmation", "保存确认", "Confirmation d’enregistrement");
        case 0x6e435057: return L("Power menu", "关机菜单", "Menu d’arrêt");
        case 0x6e434254: return L("Battery", "电池", "Batterie");
        case 0x6e434446: return L("File browser", "文件浏览器", "Explorateur de fichiers");
        case 0x6e43514c: return L("Quick launch", "快捷启动", "Lanceur");
        case 0x6e435243: return L("Recent programs", "最近程序", "Programmes récents");
        case 0x6e434153: return L("Autosave", "自动保存", "Enregistrement automatique");
        case MONITOR_ID: return L("Startup timing", "启动计时", "Chronométrage");
        default: return NULL;
    }
}

void resident_page(UiCanvas *canvas) {
    ResidentInfo modules[RESIDENT_SLOTS];
    const char *error;
    unsigned count = resident_list(modules, &error);
    if (error) {
        nconfig_error(error);
        return;
    }
    if (!count) {
        message("nKits", L("No resident modules loaded", "没有已加载的驻留模块", "Aucun module résident chargé"));
        return;
    }
    char title[80], rows[RESIDENT_SLOTS][80];
    const char *items[RESIDENT_SLOTS];
    snprintf(title, sizeof(title), L("nKits: %u/%u loaded", "nKits：已加载 %u/%u", "nKits : %u/%u chargés"), count, RESIDENT_SLOTS);
    for (unsigned i = 0; i < count; ++i) {
        const char *name = module_name(modules[i].id);
        if (name) snprintf(rows[i], sizeof(rows[i]), "%s  %u B", name, (unsigned)modules[i].size);
        else snprintf(rows[i], sizeof(rows[i]), "%08x  %u B", (unsigned)modules[i].id, (unsigned)modules[i].size);
        items[i] = rows[i];
    }
    unsigned selected = 0;
    for (;;) {
        int choice = ui_menu(canvas, title, items, count, selected);
        if (choice < 0) break;
        selected = choice;
        const ResidentInfo *item = modules + choice;
        const char *yes = L("Yes", "是", "Oui"), *no = L("No", "否", "Non");
        char text[320];
        snprintf(text, sizeof(text), L("Loaded; state: %u B\nID: %08x  Build: %.12s\nTimer: %s  Events: %s\nExplorer policy: %s\nTo unload, disable the feature or startup entry and restart.",
                                       "已加载；状态数据：%u B\nID：%08x  构建：%.12s\n定时回调：%s  事件回调：%s\n文件浏览策略：%s\n如需卸载，请停用功能或启动项后重启。",
                                       "Chargé ; état : %u B\nID : %08x  Version : %.12s\nMinuteur : %s  Événements : %s\nRègle d’exploration : %s\nDésactivez la fonction ou l’entrée de démarrage et redémarrez."),
                 (unsigned)item->size, (unsigned)item->id, item->build,
                 item->tick ? yes : no, item->event ? yes : no, item->explorer ? yes : no);
        message(items[choice], text);
    }
}
