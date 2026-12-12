#include "../src/power.c"
#include "config.h"
#include "files.h"
#include "common/browser.h"

#include <assert.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/mman.h>

static char documents[] = "/tmp/nconfig-power-XXXXXX";
static char path[FILENAME_MAX];
static Power *running;
static void (*action)(void *, unsigned, unsigned);
static bool menu_active, menu_ok, native_ok, powered_off;
static ResidentTick power_tick;
static ResidentEvent power_event;
static uint32_t *phase;
static unsigned char *mode;

static void set_mode(unsigned char value) { *mode = value; }

static void native_fixture(void) {
    memset((void *)0x10000000u, 0, 0x1000000);
    uint32_t *p = (uint32_t *)0x10005000u;
    mode = (unsigned char *)0x10f00400u;
    p[0] = p[4] = 0xe59f3004u;
    p[1] = 0xe5c30000u; p[2] = p[6] = 0xe12fff1eu;
    p[3] = p[7] = (uintptr_t)mode; p[5] = 0xe5d30000u;
    uint32_t *get = p + 0x19c / 4;
    get[0] = 0xe59f2140u; get[1] = 0xe92d4010u; get[2] = 0xe5d23000u;
    get[3] = 0xe24dd010u; get[4] = 0xe3530006u; get[5] = 0x979ff103u;
    get[(0x140 + 8) / 4] = (uintptr_t)mode;
    uint32_t *hibernate = p + 0x380 / 4;
    get[13] = (uintptr_t)hibernate;
    hibernate[0] = 0xe3a03005u; hibernate[1] = 0xe1a04003u;
    uint32_t *q = p + 0x3e0 / 4;
    q[0] = 0xe92d4010u;
    q[1] = 0xeb000000u | (((uintptr_t)get - (uintptr_t)(q + 3)) >> 2 & 0xffffffu);
    q[2] = 0xe3a01004u; q[3] = 0xe1a04000u; q[4] = 0xe59f00b8u;
    q[6] = 0xe3540005u; q[7] = 0x979ff104u;
    uint32_t *context = (uint32_t *)0x10f00000u;
    q[(4 * 4 + 8 + 0xb8) / 4] = 0x10f00500u;
    uint32_t *action = p + 0x500 / 4;
    q[14] = (uintptr_t)action;
    action[0] = 0xe59f0090u; action[1] = 0xe3a02000u; action[2] = 0xe3a0100du;
    action[(8 + 0x90) / 4] = (uintptr_t)context;
    memcpy(context + 1, "sm_power", 9);
    context[9] = 21; context[10] = 18; context[12] = 0x10f00200u;
    uint32_t *names = (uint32_t *)(uintptr_t)context[12];
    names[1] = 0x10f00300u; names[7] = 0x10f00310u;
    memcpy((void *)(uintptr_t)names[1], "Active", 7);
    memcpy((void *)(uintptr_t)names[7], "Ship Mode", 10);
    phase = context + 0x98 / 4; *phase = 1;
}

const char *get_documents_dir(void) { return documents; }

static void native_power(struct s_ns_event *packet, unsigned short key, BOOL up, BOOL translate) {
    assert(packet->timestamp == 0 && packet->type == 0 && packet->ascii == 0);
    assert(packet->key == 0 && packet->cursor_x == 0 && packet->cursor_y == 0);
    assert(packet->unknown == 0 && packet->modifiers == 4 && packet->click == 0);
    if (key == 0xf000 && up == FALSE && translate == TRUE) {
        assert(*mode == 6);
        *phase = 4;
        powered_off = true;
    }
}

void *resident_native(unsigned syscall) {
    assert(syscall == e_send_key_event);
    return native_ok ? native_power : NULL;
}

void *resident_find(uint32_t id, const char *build, size_t size, const char **error) {
    assert(id == POWER_ID && !strcmp(build, NKITS_BUILD_ID) && size == sizeof(Power));
    *error = NULL;
    return running;
}

void *resident_install(uint32_t id, const char *build, void *data, size_t size,
                       ResidentTick tick_fn, ResidentEvent event_fn, bool *fresh, const char **error) {
    power_tick = tick_fn; power_event = event_fn;
    resident_find(id, build, size, error);
    *fresh = !running;
    if (*fresh) { running = data; running->set_mode = set_mode; }
    return running;
}

bool settings_menu(SettingsMenu *menu, SettingsItem item, bool enabled,
                   void (*callback)(void *, unsigned, unsigned), const char **error) {
    assert(item == SETTINGS_POWER);
    if (!menu_ok) { *error = "menu conflict"; return false; }
    menu->enabled = menu_active = enabled;
    action = callback;
    *error = NULL;
    return true;
}

static void write_config(const void *text, size_t length) {
    FILE *file = fopen(path, "wb");
    assert(file && fwrite(text, 1, length, file) == length && !fclose(file));
}

static void reset(const char *text) {
    storage = (Power){0};
    native_fixture();
    state = running = NULL;
    retained = menu_active = powered_off = false;
    menu_ok = native_ok = true;
    action = NULL;
    write_config(text, strlen(text));
    power_tick = NULL; power_event = NULL;
}

static void flag(const char *key, const char *expected) {
    Config cfg = {0};
    const char *value;
    size_t length;
    assert(config_load(&cfg, path));
    assert(config_get(&cfg, key, &value, &length));
    assert(length == strlen(expected) && !memcmp(value, expected, length));
    config_free(&cfg);
}


static void persistence(void) {
    const char *error;
    reset("system_pinyin=1\nskip_save_confirmation=1\n");
    assert(power_init(&error) && !power_enabled() && !menu_active && !running && !power_retained());
    assert(power_set_enabled(true, &error) && power_enabled() && menu_active && power_retained());
    flag(POWER_KEY, "1"); flag("system_pinyin", "1"); flag("skip_save_confirmation", "1");
    retained = false; state = NULL;
    assert(power_init(&error) && power_enabled() && menu_active && !power_retained());
    assert(power_set_enabled(false, &error) && !power_enabled() && !menu_active);
    flag(POWER_KEY, "0"); flag("system_pinyin", "1"); flag("skip_save_confirmation", "1");
    assert(power_set_enabled(true, &error) && !power_retained());
}

static void activation(void) {
    const char *error;
    reset("power_off_menu=1\n");
    assert(power_init(&error) && menu_active);
    action(NULL, 0, 0);
    assert(!powered_off);
    action(NULL, 0, 0x14c0b);
    assert(powered_off);
    assert(*mode == 6 && state->pending);
    power_tick(state);
    assert(*mode == 6);
    *phase = 7;
    power_tick(state);
    assert(*mode == 0 && !state->pending);
    *phase = 1;
    powered_off = false;
    action(NULL, 0, 0x14c0d);
    assert(powered_off);
    *phase = 7;
    power_tick(state);
    assert(*mode == 0 && !state->pending);
    *phase = 1;
    assert(power_set_enabled(false, &error));
    powered_off = false;
    action(NULL, 0, 0x14c0b);
    assert(!powered_off && !menu_active);
}

static void cancellation(void) {
    const char *error;
    reset("power_off_menu=1\n");
    *mode = 3;
    assert(power_init(&error));
    action(NULL, 0, 0x14c0b);
    assert(*mode == 6);
    power_tick(state);
    *phase = 1;
    struct s_ns_event packet = {0};
    power_event(state, &packet);
    assert(*mode == 3 && !state->pending);

    action(NULL, 0, 0x14c0b);
    *phase = 1;
    power_tick(state);
    assert(*mode == 6 && state->pending);
    *phase = 4;
    power_event(state, &packet);
    *phase = 1;
    power_tick(state);
    assert(*mode == 3 && !state->pending);

    action(NULL, 0, 0x14c0b);
    assert(power_set_enabled(false, &error));
    assert(*mode == 3 && !state->pending);
}

static void failures(void) {
    const char *error;
    reset("power_off_menu=0\n");
    assert(power_init(&error));
    menu_ok = false;
    assert(!power_set_enabled(true, &error) && !power_enabled() && !menu_active);
    assert(!strcmp(power_issue(), "menu conflict"));
    flag(POWER_KEY, "0");

    reset("power_off_menu=0\n");
    assert(power_init(&error));
    native_ok = false;
    assert(!power_set_enabled(true, &error) && !power_enabled() && !menu_active);
    assert(!strcmp(error, "Native power off unavailable"));
    flag(POWER_KEY, "0");

    reset("power_off_menu=0\n");
    assert(power_init(&error));
    ((uint32_t *)0x10005000u)[0x19c / 4 + 4] = 0xe3530005u;
    assert(!power_set_enabled(true, &error) && !power_enabled() && !menu_active && !running);
    flag(POWER_KEY, "0");

    static const char invalid[] = "system_pinyin=1\0vendor.flag=keep\n";
    reset("power_off_menu=0\n");
    assert(power_init(&error));
    write_config(invalid, sizeof(invalid) - 1);
    assert(!power_set_enabled(true, &error) && !power_enabled() && !menu_active);
    char actual[sizeof(invalid)];
    FILE *file = fopen(path, "rb");
    assert(file && fread(actual, 1, sizeof(actual), file) == sizeof(invalid) - 1 && !fclose(file));
    assert(!memcmp(actual, invalid, sizeof(invalid) - 1));

    reset("power_off_menu=1\n");
    assert(power_init(&error) && power_enabled());
    powered_off = false;
    write_config(invalid, sizeof(invalid) - 1);
    assert(!power_set_enabled(false, &error) && !power_enabled() && !menu_active);
    action(NULL, 0, 0x14c0d);
    assert(!powered_off);
}

static void cleanup(void) {
    char error[FILENAME_MAX + 160];
    assert(!munmap((void *)0x10000000u, 0x1000000));
    assert(files_delete(documents, error, sizeof(error)));
}

int main(void) {
    assert(mmap((void *)0x10000000u, 0x1000000, PROT_READ | PROT_WRITE,
                MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) == (void *)0x10000000u);
    assert(mkdtemp(documents) && !atexit(cleanup));
    assert(browser_join_path(path, sizeof(path), documents, "ndless/nkits"));
    char error[FILENAME_MAX + 160];
    assert(files_mkdirs(path, error, sizeof(error)));
    assert(browser_join_path(path, sizeof(path), documents, "ndless/nkits/nconfig.cfg"));
    persistence(); activation(); cancellation(); failures();
    puts("nConfig power menu tests passed");
    return 0;
}
