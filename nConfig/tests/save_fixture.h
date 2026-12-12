#ifndef NCONFIG_SAVE_FIXTURE_H
#define NCONFIG_SAVE_FIXTURE_H

#include "../src/save.c"
#include "files.h"
#include "config.h"
#include "common/browser.h"

#include <assert.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

static char documents[] = "/tmp/nconfig-save-XXXXXX";
static char preferences[FILENAME_MAX], path[FILENAME_MAX];
static void *running;
static ResidentTick callback;
static ResidentEvent event_callback;
static unsigned installs, cache_flushes;
static bool reject_install, reject_publish, reject_find;
static bool at_startup;

bool nl_isstartup(void) { return at_startup; }

const char *get_documents_dir(void) { return documents; }
void clear_cache(void) { ++cache_flushes; }
unsigned resident_lock(void) { return 0; }
void resident_unlock(unsigned mask) { (void)mask; }
void *resident_find(uint32_t id, const char *build, size_t size, const char **error) {
    assert(id == SAVE_ID && !strcmp(build, NKITS_BUILD_ID) && size == sizeof(Save));
    *error = reject_find ? "Resident hook conflict" : NULL;
    return reject_find ? NULL : running;
}
void *resident_install(uint32_t id, const char *build, void *data, size_t size,
                       ResidentTick tick_callback, ResidentEvent event,
                       bool *fresh, const char **error) {
    assert(id == SAVE_ID && !strcmp(build, NKITS_BUILD_ID) && size == sizeof(Save) && event);
    ++installs;
    *error = reject_install ? "Resident installation rejected" : NULL;
    if (reject_install) return NULL;
    *fresh = !running;
    if (!running) {
        nl_set_resident();
        running = data; callback = tick_callback; event_callback = event;
    }
    return running;
}
int resident_publish(volatile uint32_t *entry, uint32_t *target, uint32_t first, uint32_t second) {
    if (reject_publish || entry[0] != first || entry[1] != second) return 0;
    entry[1] = (uint32_t)(uintptr_t)target;
    entry[0] = JUMP;
    clear_cache();
    return 1;
}

static void write_config(const char *text) {
    FILE *file = fopen(path, "wb");
    assert(file && fwrite(text, 1, strlen(text), file) == strlen(text) && !fclose(file));
}

static void expect_setting(const char *expected) {
    Config cfg = {0};
    const char *value;
    size_t length;
    assert(config_load(&cfg, path));
    bool exists = config_get(&cfg, SAVE_KEY, &value, &length);
    if (expected) assert(exists && length == strlen(expected) && !memcmp(value, expected, length));
    else assert(!exists);
    assert(config_get(&cfg, "system_pinyin", &value, &length) && length == 1 && value[0] == '1');
    assert(config_get(&cfg, "pinyin_abbreviation", &value, &length) && length == 1 && value[0] == '1');
    assert(config_get(&cfg, "vendor.flag", &value, &length) && length == 4 && !memcmp(value, "keep", 4));
    config_free(&cfg);
}

static void native(volatile uint32_t *entry) {
    static const uint32_t words[] = {
        0xe92d4ff0u, 0xe59f529cu, 0xe2504000u, 0xe5953000u,
        0xe24ddf45u, 0xe58d310cu, 0x13a03000u, 0x15843000u,
        0xe3510000u, 0x13a03000u, 0x15813000u, 0xe3520000u,
        0x13a03000u, 0x15823000u, 0xe1a07001u, 0xe1a06002u
    };
    memcpy((void *)entry, words, sizeof(words));
}

static void reset(uint32_t marker, const char *setting) {
    running = state = NULL;
    callback = NULL; event_callback = NULL;
    memset(&storage, 0, sizeof(storage));
    retained = reject_install = reject_publish = reject_find = false;
    at_startup = false;
    installs = cache_flushes = 0;
    *(uint32_t *)0x10000020u = marker;
    volatile uint32_t *entry = save_entry();
    if (entry) native(entry);
    char text[512];
    snprintf(text, sizeof(text), "# preserved\nsystem_pinyin=1\npinyin_abbreviation=1\nvendor.flag=keep\n%s", setting);
    write_config(text);
}

static uint32_t *startup(volatile uint32_t *entry) {
    at_startup = true;
    uint32_t *hook = (uint32_t *)0x10100100u, *body = hook - 18;
    memset(body, 0, (256 + 18) * sizeof(*body));
    static const uint32_t code[] = {
        0xe59f3038u, 0xe5933000u, 0xe5932000u, 0xe3520000u,
        0x13a01000u, 0x15821000u, 0xe59f2024u, 0xe5832000u,
        0xe52de004u, 0xe28fe020u, 0xe59ee000u, 0xe52de004u,
        0xe89d6000u, 0xe8bd5fffu, 0xe12fff1eu, 0xe12fff1eu
    };
    memcpy(body, code, sizeof(code));
    body[16] = (uint32_t)(uintptr_t)(hook + 1); body[17] = 0x13f2u;
    hook[0] = 0xea000000u; hook[1] = 0;
    hook[2] = 0xe92d5fffu; hook[3] = 0xe50d0004u; hook[4] = 0xe24f0014u;
    hook[5] = 0xe580d000u; hook[6] = 0xe51d0004u;
    hook[7] = 0xea000000u | ((uint32_t)(body - (hook + 9)) & 0xffffffu);
    uint32_t *record = (uint32_t *)0x10102000u;
    record[0] = entry[0]; record[1] = entry[1];
    record[2] = JUMP; record[3] = (uint32_t)(uintptr_t)(entry + 2);
    uint32_t *install = hook + 0x224 / 4;
    const uint32_t instructions[] = {
        0xe59f202cu, 0xe2831008u, 0xe582142cu, 0xe5931000u,
        0xe5821420u, 0xe59f101cu, 0xe5930004u, 0xe5831000u,
        0xe5820424u, 0xe59f0010u, 0xe5830004u, 0xe5821428u,
        0xeb000000u, (uint32_t)(uintptr_t)record - 0x420u, JUMP, (uint32_t)(uintptr_t)hook
    };
    memcpy(install, instructions, sizeof(instructions));
    entry[0] = JUMP; entry[1] = (uint32_t)(uintptr_t)hook;
    return hook;
}

static bool program_resident;
void nl_set_resident(void) { program_resident = true; }

static void cleanup(void) {
    char error[FILENAME_MAX + 160];
    assert(files_delete(documents, error, sizeof(error)));
    assert(!munmap((void *)0x10000000u, 0x200000));
}

static void setup(void) {
    assert(mmap((void *)0x10000000u, 0x200000, PROT_READ | PROT_WRITE,
                MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) == (void *)0x10000000u);
    assert(mkdtemp(documents) && !atexit(cleanup));
    char legacy[FILENAME_MAX];
    assert(browser_join_path(legacy, sizeof(legacy), documents, "nconfig.cfg"));
    FILE *file = fopen(legacy, "wb");
    assert(file && fputs("system_pinyin=1\npinyin_abbreviation=1\nvendor.flag=keep\n", file) >= 0 && !fclose(file));
    const char *error;
    *(uint32_t *)0x10000020u = 0x1042aee0u; native(save_entry());
    assert(save_init(&error) && !save_enabled() && access(legacy, F_OK));
    assert(browser_join_path(preferences, sizeof(preferences), documents, "ndless/nkits"));
    assert(browser_join_path(path, sizeof(path), preferences, "nconfig.cfg"));
    expect_setting(NULL);
}

#endif
