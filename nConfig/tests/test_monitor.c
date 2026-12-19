#define _GNU_SOURCE
#include <libndls.h>
bool nl_isstartup(void);
#include "../src/monitor.c"
#include "files.h"

#include <assert.h>
#include <sys/mman.h>

static char root[] = "/tmp/nconfig-monitor-XXXXXX";
static uint32_t *const loader = (void *)0x10002000u;
static uint32_t *const clock_regs = (void *)0x900d0020u;
static uint32_t seconds;
static bool startup;
static Monitor *running;
static int (*visit)(const char *, void *);
static unsigned launches, errors;
static const char *pick;
static char body[FILENAME_MAX + 128];

const char *get_documents_dir(void) { return root; }
bool nl_isstartup(void) { return startup; }
unsigned nl_ndless_rev(void) { return 2023; }
ResidentLoader resident_document_loader(void) { return (ResidentLoader)(loader + 0x9e4 / 4); }
uint32_t resident_seconds(void) { return seconds; }

static void *map(uintptr_t address) {
    void *p = mmap((void *)address, 4096, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    assert(p == (void *)address);
    return p;
}

static int run(const char *path, void **resident) {
    assert(!resident);
    ++launches;
    if (!strcmp(path, "./ndless/startup/A")) return 0xdead;
    if (!strcmp(path, "./ndless/startup/clock.tns")) {
        clock_regs[2] = 0x80;
        return 0;
    }
    assert(!strcmp(path, "./ndless/startup/A/测试.tns"));
    /* 2.25 seconds, including a counter rollover and an RTC rollover. */
    seconds += 3;
    clock_regs[1] -= 73728;
    return 17;
}

void *resident_find(uint32_t id, const char *build, size_t size, const char **error) {
    assert(id == MONITOR_ID && !strcmp(build, NKITS_BUILD_ID) && size == sizeof(Monitor));
    *error = NULL;
    return running;
}

void *resident_install(uint32_t id, const char *build, void *data, size_t size,
                       ResidentTick tick, ResidentEvent event, bool *fresh, const char **error) {
    assert(!tick && !event);
    *fresh = !resident_find(id, build, size, error);
    if (*fresh) running = data;
    return running;
}

int resident_publish(volatile uint32_t *entry, uint32_t *target, uint32_t first, uint32_t second) {
    if (entry[0] != first || entry[1] != second) return 0;
    running->run = run;
    visit = (int (*)(const char *, void *))target;
    return 1;
}

unsigned resident_list(ResidentInfo modules[RESIDENT_SLOTS], const char **error) {
    *error = NULL;
    if (!running) return 0;
    modules[0] = (ResidentInfo){0x4e434c4b, 546, "abcdef123456", true, true, false};
    modules[1] = (ResidentInfo){0x76543210, 79, "bcde12345678", false, false, true};
    return 2;
}

const char *ui_text(const char *en, const char *zh, const char *fr) {
    (void)zh; (void)fr;
    return en;
}
void nconfig_error(const char *error) { assert(error && *error); ++errors; }
void wait_no_key_pressed(void) {}
void ui_message(const char *title, const char *text) {
    (void)title;
    strcpy(body, text);
}
int ui_menu(UiCanvas *canvas, const char *title, const char *const *items,
            unsigned count, unsigned selected) {
    (void)canvas; (void)title; (void)selected;
    if (!pick) return -1;
    for (unsigned i = 0; i < count; ++i) {
        if (!strcmp(pick, items[i])) {
            pick = NULL;
            return i;
        }
    }
    assert(0);
    return -1;
}

int main(void) {
    assert(mkdtemp(root));
    void *code = map((uintptr_t)loader), *clock = map(0x900d0000u);
    clock_regs[2] = 0x80;
    uint32_t *cb = loader + 4;
    const uint32_t words[] = {0xe3a02000, 0xe1a03001, 0xe1a01002, 0xeafffe27,
                               0xe3a01000, 0xe92d4010, 0xebfffff8, 0xe3a00000, 0xe8bd8010};
    memcpy(loader, words, sizeof(words));
    loader[0x9e4 / 4] = 0xe3a03000;
    loader[0x9e4 / 4 + 1] = 0xeafffbb0;
    const char *error;
    startup = true;
    assert(monitor_init(&error) && !monitor_retained());
    startup = false;
    resident_page(NULL);
    assert(strstr(body, "No resident modules"));
    pick = "Next startup: off";
    monitor_page(NULL);
    assert(errors == 1 && !visit);
    cb[0x368 / 4] = (uintptr_t)cb;
    pick = "Next startup: off";
    monitor_page(NULL);
    assert(strstr(body, "ndless/startup"));
    assert(monitor_init(&error) && !running && !visit);
    startup = true;
    assert(monitor_init(&error) && monitor_retained() && visit);
    assert(!visit("./ndless/startup/A", NULL));
    clock_regs[1] = 300;
    seconds = UINT32_MAX - 1;
    assert(!visit("./ndless/startup/A/测试.tns", NULL));
    clock_regs[2] = 0;
    assert(!visit("./ndless/startup/clock.tns", NULL));
    assert(launches == 3);
    startup = false;
    pick = "2 entries, 2250 ms, 1 missed";
    monitor_page(NULL);
    pick = "2250 ms  A/测试.tns";
    monitor_page(NULL);
    assert(strstr(body, "Return code: 17"));
    pick = "<1 ms  A";
    monitor_page(NULL);
    assert(strstr(body, "Not run"));
    pick = "Next startup: on";
    monitor_page(NULL);
    bool enabled = true;
    assert(settings_flag(MONITOR_KEY, &enabled, false, &error) && !enabled);
    pick = "nClock  546 B";
    resident_page(NULL);
    assert(strstr(body, "abcdef123456") && strstr(body, "Events: Yes"));
    pick = "76543210  79 B";
    resident_page(NULL);
    assert(strstr(body, "Explorer policy: Yes") && launches == 3 && errors == 1);
    assert(milliseconds(elapsed((Stamp){10, 0}, (Stamp){12, 16384})) == 1500);
    assert(milliseconds(elapsed((Stamp){10, 100}, (Stamp){11, 99})) == 0);
    while (storage.first) {
        Sample *next = storage.first->next;
        free(storage.first);
        storage.first = next;
    }
    assert(!munmap(code, 4096) && !munmap(clock, 4096));
    assert(files_delete(root, body, sizeof(body)));
    puts("nConfig startup monitor tests passed");
    return 0;
}
