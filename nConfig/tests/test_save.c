#include "save_fixture.h"

static void test_native(void) {
    const uint32_t markers[] = {0x10429ec0u, 0x1042a600u, 0x1042aee0u};
    const uintptr_t addresses[] = {0x10027bdcu, 0x10027cbcu, 0x10027cecu};
    const char *error;
    for (unsigned i = 0; i < 3; ++i) {
        reset(markers[i], "");
        volatile uint32_t *entry = save_entry();
        assert((uintptr_t)entry == addresses[i]);
        assert(save_init(&error) && !save_enabled() && !save_retained() && !installs);
        expect_setting(NULL);
        assert(save_set_enabled(true, &error) && save_enabled() && save_retained());
        assert(entry[0] == JUMP && entry[1] == (uint32_t)(uintptr_t)skip);
        unsigned flag = 0x1234;
        assert(skip(&flag) == 0x13f2u && !flag && skip(NULL) == 0x13f2u);
        assert(save_init(&error) && save_enabled() && installs == 1);
        expect_setting("1");
        assert(save_set_enabled(false, &error) && !save_enabled() && native_entry(entry, 0));
        expect_setting("0");
        assert(save_set_enabled(true, &error) && installs == 1);
        assert(save_set_enabled(false, &error) && native_entry(entry, 0));
    }
}

static void test_startup(void) {
    const char *error;
    struct s_ns_event key = {.type = 8};
    reset(0x1042aee0u, "skip_save_confirmation=1\n");
    volatile uint32_t *entry = save_entry();
    uint32_t *hook = startup(entry), *record = (uint32_t *)0x10102000u;
    uint32_t original_owner = entry[1];
    assert(save_init(&error) && save_enabled() && state->pending);
    assert(!callback(running) && entry[1] == original_owner && !cache_flushes);
    hook[1] = 0x1800f710u;
    assert(!callback(running) && !state->pending && owned(state) && cache_flushes == 1);
    /* The new Ndless teardown may run after our timer has adopted the stub. */
    entry[0] = record[0]; entry[1] = record[1];
    event_callback(running, &key);
    assert(key.type == 8 && owned(state) && cache_flushes == 2);
    assert(save_set_enabled(false, &error) && native_entry(entry, 0));

    reset(0x1042aee0u, "skip_save_confirmation=1\n");
    entry = save_entry(); hook = startup(entry);
    assert(save_init(&error) && state->pending);
    assert(save_set_enabled(false, &error) && !save_enabled() && !state->pending);
    assert(native_entry(entry, 0) && !callback(running));
    expect_setting("0");

    reset(0x1042aee0u, "");
    entry = save_entry(); hook = startup(entry);
    assert(save_init(&error) && !save_enabled() && state->pending && save_retained());
    assert(!callback(running) && entry[1] == (uint32_t)(uintptr_t)hook);
    event_callback(running, &key);
    assert(native_entry(entry, 0) && !state->pending);
    expect_setting(NULL);

    reset(0x1042aee0u, "");
    entry = save_entry(); startup(entry); at_startup = false;
    assert(save_init(&error) && !save_enabled() && !installs && native_entry(entry, 0));

    reset(0x1042aee0u, "skip_save_confirmation=1\n");
    entry = save_entry(); startup(entry); at_startup = false;
    assert(save_init(&error) && save_enabled() && !state->pending && owned(state));

    reset(0x1042aee0u, "");
    entry = save_entry(); hook = startup(entry); hook[1] = 0x1800f710u;
    assert(save_init(&error) && !save_enabled() && !installs && native_entry(entry, 0));

    reset(0x1042aee0u, "skip_save_confirmation=1\n");
    entry = save_entry(); startup(entry);
    assert(save_init(&error) && state->pending);
    native(entry);
    assert(!callback(running) && owned(state) && !state->pending);
}

static void test_ownership(void) {
    const char *error;
    reset(0x1042aee0u, "");
    volatile uint32_t *entry = save_entry();
    entry[0] = JUMP; entry[1] = 0x13fffffcu;
    assert(save_init(&error) && !save_enabled());
    assert(!save_set_enabled(true, &error) && strstr(error, "conflict") && !installs);
    assert(entry[0] == JUMP && entry[1] == 0x13fffffcu);
    native(entry); startup(entry);
    ((uint32_t *)0x10100100u)[2] ^= 1;
    assert(!save_set_enabled(true, &error) && !installs);
    native(entry); entry[5] ^= 1;
    assert(!save_set_enabled(true, &error) && !installs);
    native(entry);
    assert(save_set_enabled(true, &error));
    uint32_t target = entry[1];
    entry[1] = 0x10101000u;
    struct s_ns_event key = {.type = 8};
    event_callback(running, &key);
    assert(save_issue() && key.type == 8 && entry[1] == 0x10101000u);
    assert(!save_set_enabled(false, &error) && save_enabled() && entry[1] == 0x10101000u);
    expect_setting("1");
    entry[1] = target;
    assert(save_set_enabled(false, &error) && native_entry(entry, 0));
    reset(0x1042aee0u, "skip_save_confirmation=1\n");
    entry = save_entry(); startup(entry);
    assert(save_init(&error));
    entry[1] = 0x13fffffcu;
    assert(!callback(running) && save_issue() && !state->pending);
    assert(entry[0] == JUMP && entry[1] == 0x13fffffcu);

    reset(0x1042aee0u, "skip_save_confirmation=1\n");
    entry = save_entry(); uint32_t *hook = startup(entry);
    uint32_t *record = (uint32_t *)0x10102000u;
    record[0] ^= 1;
    assert(!save_init(&error) && !installs && entry[1] == (uint32_t)(uintptr_t)hook);
    native(entry); hook = startup(entry);
    record[3] += 4;
    assert(!save_init(&error) && !installs && entry[1] == (uint32_t)(uintptr_t)hook);
    native(entry); hook = startup(entry);
    hook[0x224 / 4 + 13] = 0x13fffffcu;
    assert(!save_init(&error) && !installs && entry[1] == (uint32_t)(uintptr_t)hook);
    native(entry); hook = startup(entry);
    assert(save_init(&error) && state->pending);
    record[1] ^= 1; hook[1] = 0x1800f710u;
    event_callback(running, &key);
    assert(save_issue() && entry[1] == (uint32_t)(uintptr_t)hook);
}

static void test_faults(void) {
    const char *error;
    reset(0x1042aee0u, "");
    assert(save_init(&error));
    reject_install = true;
    assert(!save_set_enabled(true, &error) && !save_enabled() && !save_retained());
    assert(native_entry(save_entry(), 0)); expect_setting(NULL);
    reject_install = false; reject_publish = true;
    assert(!save_set_enabled(true, &error) && !save_enabled() && save_retained());
    assert(native_entry(save_entry(), 0)); expect_setting(NULL);
    reject_publish = false;
    char backup[FILENAME_MAX];
    assert(snprintf(backup, sizeof(backup), "%s.nconfig.backup", path) < (int)sizeof(backup));
    FILE *file = fopen(backup, "wb"); assert(file && !fclose(file));
    assert(!save_set_enabled(true, &error) && !save_enabled() && native_entry(save_entry(), 0));
    expect_setting(NULL);
    assert(!unlink(backup) && save_set_enabled(true, &error));
    file = fopen(backup, "wb"); assert(file && !fclose(file));
    assert(!save_set_enabled(false, &error) && !save_enabled() && native_entry(save_entry(), 0));
    assert(strstr(error, "restored for this session")); expect_setting("1");
    assert(!unlink(backup));
    reset(0x1042aee0u, "");
    file = fopen(path, "ab"); assert(file && fputc(0, file) == 0 && !fclose(file));
    assert(!save_init(&error) && !save_enabled() && !installs && native_entry(save_entry(), 0));
    reset(0x1042aee0u, ""); reject_find = true;
    assert(!save_init(&error) && !save_enabled() && !installs);
    reset(0x1042aee0u, "");
    volatile uint32_t *entry = save_entry();
    uint32_t *hook = startup(entry);
    reject_install = true;
    assert(!save_init(&error) && !save_retained() && entry[1] == (uint32_t)(uintptr_t)hook);
    reject_install = false;
    assert(save_init(&error) && !save_enabled() && state->pending);
    file = fopen(backup, "wb"); assert(file && !fclose(file));
    assert(!save_set_enabled(true, &error) && !save_enabled() && !state->pending);
    assert(native_entry(entry, 0));
    event_callback(running, NULL);
    assert(native_entry(entry, 0) && !save_issue());
    assert(!unlink(backup));
    expect_setting(NULL);
}

static void test_defaults(void) {
    const char *error;
    reset(0x1042aee0u, "skip_save_confirmation=true\n");
    assert(save_init(&error) && !save_enabled() && !installs);
    reset(0x1042aee0u, "skip_save_confirmation=0\nskip_save_confirmation=1\n");
    assert(save_init(&error) && !save_enabled() && !installs);
    reset(0xdeadbeefu, "");
    assert(save_init(&error) && !save_enabled() && !installs);
    assert(!save_set_enabled(true, &error) && strstr(error, "6.4.0.74"));
    expect_setting(NULL);
    reset(0xdeadbeefu, "skip_save_confirmation=1\n");
    assert(!save_init(&error) && !save_enabled() && !installs);
    assert(save_set_enabled(false, &error)); expect_setting("0");
}

int main(void) {
    setup();
    test_native(); test_startup(); test_ownership(); test_faults(); test_defaults();
    puts("nConfig native save hook tests passed");
    return 0;
}
