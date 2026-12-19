#include "ime_platform.h"

#include <libndls.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        exit(1); \
    } \
} while (0)

#define ROM_ADDRESS 0x10000000u
#define ROM_SIZE 0xd40000u
#define JUMP 0xe51ff004u

typedef struct {
    uintptr_t address;
    uint32_t words[4];
} Fingerprint;

typedef struct {
    uint32_t marker;
    uintptr_t event, rollback, d2, entry, ml_entry;
    uint32_t entry_event, ml_event, event_call;
    Fingerprint functions[3];
} Native;

static const Native cas = {
    0x1042aee0u, 0x105152d4u, 0x1058b08cu,
    0x10bb7874u, 0x10bd2d5cu, 0x10bd2a40u,
    0x1060b46cu, 0x106078e0u, 0xebfff682u,
    {
        {0x10030668u, {0xe92d4010u, 0xebffffb2u, 0xe3500000u, 0x18bd8010u}},
        {0x10031598u, {0xe92d4010u, 0xebfffc31u, 0xe3500000u, 0x08bd8010u}},
        {0x10066d38u, {0xe3510000u, 0x13500000u, 0xe92d4070u, 0xe1a05001u}}
    }
};

static const Native noncas = {
    0x10429ec0u, 0x105142b4u, 0x1058a064u,
    0x10b4ee1cu, 0x10b6a304u, 0x10b69fe8u,
    0x1060a2ccu, 0x10606740u, 0xebfff682u,
    {
        {0x10030558u, {0xe92d4010u, 0xebffffb2u, 0xe3500000u, 0x18bd8010u}},
        {0x10031488u, {0xe92d4010u, 0xebfffc31u, 0xe3500000u, 0x08bd8010u}},
        {0x100670f8u, {0xe3510000u, 0x13500000u, 0xe92d4070u, 0xe1a05001u}}
    }
};

static unsigned model = 1, subtype = 2, revision = 2023;
static unsigned publish_calls, fail_publish, lock_depth, losses, rollbacks;
static void *rom, *original;
static unsigned char *undo;
static const Native *native;
static ImePlatform *platform;
static uint64_t editor[40], entry[32], other_editor[40];
static int root, other_root, options[2];
static void *live_root, *live_focus;
static bool change_epoch;
static uint16_t document[32];
static size_t document_length, saved_length;
static ImeTarget submitted;
static const uint16_t candidate[] = {0x4f60, 0x597d, 0};

static enum {
    ACCEPT, IGNORE, UNHANDLED, REJECT, NESTED_EDIT, DUPLICATE,
    CHANGE_FOCUS, CHANGE_ROOT, LOSE, CHANGE_HOOK, REENTER
} dispatch_mode;
static ImeSubmitResult inner_result;

int ime_platform_event(void *value, void *event);
void ime_platform_rollback(void *value);

unsigned hwtype(void) { return model; }
unsigned int nl_hwsubtype(void) { return subtype; }
unsigned int nl_ndless_rev(void) { return revision; }

void ime_event_entry(void) {}
void ime_rollback_entry(void) {}
void ime_glyph_entry(void) {}
void ime_copy_entry(void) {}
uint32_t ime_glyph_resume;
void clear_cache(void) { CHECK(lock_depth == 1); }

unsigned resident_lock(void) {
    CHECK(lock_depth++ == 0);
    return 0x80;
}

void resident_unlock(unsigned mask) {
    CHECK(mask == 0x80 && lock_depth-- == 1);
}

int resident_publish(volatile uint32_t *address, uint32_t *gate,
                     uint32_t first, uint32_t second) {
    CHECK(lock_depth == 1);
    CHECK(address[0] == first && address[1] == second);
    if (++publish_calls == fail_publish) return 0;
    address[1] = (uint32_t)(uintptr_t)gate;
    address[0] = JUMP;
    return 1;
}

static uint32_t *words(uintptr_t address) {
    return (uint32_t *)address;
}

static void pointer(void *object, size_t offset, void *value) {
    memcpy((char *)object + offset, &value, sizeof(value));
}

static void lost(void *context) {
    CHECK(context == &losses);
    ++losses;
}

static void *get_root(void) {
    if (change_epoch) ++platform->epoch;
    return live_root;
}

static void *get_focus(void) {
    return live_focus;
}

static void rollback(void *value) {
    CHECK(value == editor);
    ++rollbacks;
    document_length = saved_length;
    document[document_length] = 0;
}

static int handle_event(void *value, void *event) {
    CHECK(value == editor || value == other_editor);
    unsigned type = *(const unsigned char *)event;
    if (value == other_editor) {
        CHECK(type == 0x51);
        return 0;
    }
    if (type == 0x0b) {
        document[document_length++] = 'x';
        document[document_length] = 0;
    }
    if (type != 0x0e || dispatch_mode == UNHANDLED) return 0;
    const uint16_t *text = (const uint16_t *)(uintptr_t)((uint32_t *)event)[3];
    CHECK(text == candidate);
    while (*text) {
        CHECK(document_length + 1 < sizeof(document) / sizeof(document[0]));
        document[document_length++] = *text++;
    }
    document[document_length] = 0;
    if (dispatch_mode == REJECT) {
        pointer(editor, 0x10c, undo);
        *(unsigned *)((char *)editor + 0x110) = 1;
        ime_platform_rollback(editor);
        *(unsigned *)((char *)editor + 0x110) = 0;
    } else if (dispatch_mode == NESTED_EDIT) {
        uint32_t nested[14] = {0x0b};
        ime_platform_event(editor, nested);
    } else if (dispatch_mode == REENTER) {
        inner_result = ime_platform_submit(platform, &submitted, candidate);
    }
    return 1;
}

static int dispatch(void *value, void *event) {
    CHECK(value == &root);
    CHECK(((uint32_t *)event)[0] == 0x0e);
    CHECK(((uint32_t *)event)[3] == (uint32_t)(uintptr_t)candidate);
    for (unsigned i = 1; i < 14; ++i)
        if (i != 3) CHECK(((uint32_t *)event)[i] == 0);
    if (dispatch_mode == IGNORE) return 0;
    if (dispatch_mode == LOSE) {
        uint32_t loss[14] = {0x51};
        ime_platform_event(editor, loss);
        return 0;
    }
    ime_platform_event(editor, event);
    if (dispatch_mode == DUPLICATE) ime_platform_event(editor, event);
    if (dispatch_mode == CHANGE_FOCUS) live_focus = other_editor;
    if (dispatch_mode == CHANGE_ROOT) live_root = &other_root;
    if (dispatch_mode == CHANGE_HOOK) words(native->event)[1] ^= 4;
    return 1;
}

static void seed(const Native *profile) {
    native = profile;
    memset(rom, 0, ROM_SIZE);
    *words(0x10000020u) = profile->marker;
    for (unsigned i = 0; i < 3; ++i)
        memcpy(words(profile->functions[i].address), profile->functions[i].words, 16);
    uint32_t event[] = {0xe92d40f8u, 0xe1a04000u, 0xe1a05001u, profile->event_call};
    uint32_t rollback_words[] = {0xe92d4010u, 0xe5903110u, 0xe1a04000u, 0xe3530001u};
    memcpy(words(profile->event), event, sizeof(event));
    memcpy(words(profile->rollback), rollback_words, sizeof(rollback_words));
    words(profile->d2)[1] = profile->event;
    words(profile->entry)[1] = profile->entry_event;
    words(profile->ml_entry)[1] = profile->ml_event;
    model = 1;
    subtype = 2;
    revision = 2023;
    publish_calls = fail_publish = lock_depth = losses = rollbacks = 0;
    memcpy(original, rom, ROM_SIZE);
}

static void unchanged(void) {
    CHECK(memcmp(original, rom, ROM_SIZE) == 0);
    CHECK(lock_depth == 0);
}

static void check_hooks(const ImePlatform *p) {
    CHECK(p->opened && p->ready && p->hooks == 3);
    CHECK(p->event_entry == (uint32_t)(uintptr_t)ime_event_entry);
    CHECK(p->rollback_entry == (uint32_t)(uintptr_t)ime_rollback_entry);
    CHECK(words(native->event)[0] == JUMP && words(native->event)[1] == p->event_entry);
    CHECK(words(native->rollback)[0] == JUMP && words(native->rollback)[1] == p->rollback_entry);
    uint32_t event[] = {0xe92d40f8u, 0xe1a04000u, JUMP, native->event + 8};
    uint32_t rollback_words[] = {0xe92d4010u, 0xe5903110u, JUMP, native->rollback + 8};
    CHECK(memcmp(p->event_trampoline, event, sizeof(event)) == 0);
    CHECK(memcmp(p->rollback_trampoline, rollback_words, sizeof(rollback_words)) == 0);
    CHECK(p->handle_event == (void *)p->event_trampoline);
    CHECK(p->rollback == (void *)p->rollback_trampoline);
    CHECK((uintptr_t)p->get_root == native->functions[0].address);
    CHECK((uintptr_t)p->get_focus == native->functions[1].address);
    CHECK((uintptr_t)p->dispatch == native->functions[2].address);
    memcpy((char *)original + (native->event - ROM_ADDRESS), words(native->event), 8);
    memcpy((char *)original + (native->rollback - ROM_ADDRESS), words(native->rollback), 8);
    unchanged();
}

static void test_open(const Native *profile) {
    seed(profile);
    ImePlatform p = {0};
    const char *error = "old error";
    CHECK(ime_platform_open(&p, &losses, lost, &error));
    CHECK(error == NULL && publish_calls == 2);
    check_hooks(&p);
    CHECK(ime_platform_open(&p, NULL, lost, &error));
    CHECK(error == NULL && publish_calls == 2);
    CHECK(p.context == &losses && p.lost == lost);
    check_hooks(&p);
    words(native->event)[1] ^= 4;
    memcpy(original, rom, ROM_SIZE);
    CHECK(!ime_platform_open(&p, &losses, lost, &error));
    CHECK(error && !p.ready && publish_calls == 2);
    unchanged();
}

static void test_glyphs(const Native *profile) {
    seed(profile);
    ImePlatform p = {0};
    const char *error;
    CHECK(ime_platform_open(&p, &losses, lost, &error));
    unsigned delta = profile == &cas ? 0 : 0x1020;
    unsigned fonts = profile == &cas ? 0 : 0x68970;
    unsigned pen = profile == &cas ? 0x11493190 : 0x11429988;
    uint32_t *draw = words(0x103df380 - delta);
    uint32_t original_draw[] = {0xe92d4070, 0xe3510000, 0x13510003, 0xe1a04001};
    memcpy(draw, original_draw, sizeof(original_draw));
    words(0x103d2ae0 - delta)[0] = 0xe59f2078;
    words(0x103d2ae0 - delta)[0x84 / 4] = pen;
    words(0x103dfbe8 - delta)[0] = 0xe92d4ff0;
    words(0x103dfbe8 - delta)[0xa8 / 4] = pen;
    words(0x103dfd78 - delta)[0] = 0xe59fc204;
    words(0x103dfd78 - delta)[1] = 0xe92d40f0;
    words(0x10c632f8 - fonts)[3] = 0x687a;
    words(0x10d3af5c - fonts)[3] = 0x313172;
    memcpy(original, rom, ROM_SIZE);
    CHECK(ime_platform_glyphs(&p, true));
    CHECK(ime_platform_glyphs(&p, true));
    CHECK(ime_platform_glyphs(&p, false));
    unchanged();
    draw[1] ^= 1;
    memcpy(original, rom, ROM_SIZE);
    CHECK(!ime_platform_glyphs(&p, true));
    unchanged();
}

int ime_platform_copy(const char *text, size_t length, const uint16_t *mime);
static int copy_result;
static unsigned copies;

static int add(const char *text, size_t length, const uint16_t *mime) {
    CHECK(text && length && mime);
    return copy_result;
}

static void copied(void *context, const char *text, size_t length) {
    CHECK(context == &losses && length == 3 && !memcmp(text, "中", length));
    ++copies;
}

static void test_clipboard(const Native *profile) {
    seed(profile);
    ImePlatform p = {0};
    const char *error;
    CHECK(ime_platform_open(&p, &losses, lost, &error));
    uintptr_t offset = profile == &cas ? 0 : 0x119c;
    uint32_t *get = words(0x105edfa0 - offset), *publish = words(0x105ee21c - offset);
    uint32_t *finish = words(0x105ee20c - offset), *clear = words(0x105ee2f8 - offset);
    uint32_t getter[] = {0xe92d4ff0, 0xe59f512c, 0xe24dd00c};
    uint32_t setter[] = {0xe92d47f0, 0xe1a09000, 0xe24dd010, 0xe1a00002};
    uint32_t end[] = {0xe92d4008, profile == &cas ? 0xebea8d3a : 0xebea9290, 0xe3a00000};
    uint32_t reset[] = {0xe92d41f0, 0xe59f6190, 0xe59f4190};
    memcpy(get, getter, sizeof(getter));
    memcpy(publish, setter, sizeof(setter));
    memcpy(finish, end, sizeof(end));
    memcpy(clear, reset, sizeof(reset));
    memcpy(original, rom, ROM_SIZE);
    CHECK(ime_platform_clipboard(&p, true));
    CHECK(publish[0] == JUMP && publish[1] == (uint32_t)(uintptr_t)ime_copy_entry);
    p.add = add;
    p.copied = copied;
    uint16_t plain[] = {'t','e','x','t','/','p','l','a','i','n',0};
    uint16_t image[] = {'i','m','a','g','e',0};
    copy_result = -1;
    copies = 0;
    CHECK(ime_platform_copy("中", 3, plain) == -1 && !copies);
    copy_result = 0;
    CHECK(!ime_platform_copy("xyz", 3, image) && !copies);
    CHECK(!ime_platform_copy("中", 3, plain) && copies == 1);
    CHECK(ime_platform_clipboard(&p, false));
    unchanged();
    finish[1] ^= 4;
    CHECK(!ime_platform_clipboard(&p, true));
    finish[1] ^= 4;
    unchanged();
}

static void test_unsupported(const Native *profile) {
    for (unsigned i = 0; i < 7; ++i) {
        seed(profile);
        if (i == 0) model = 0;
        if (i == 1) model = 2;
        if (i == 2) subtype = 0;
        if (i == 3) subtype = 1;
        if (i == 4) subtype = 3;
        if (i == 5) revision = 2022;
        if (i == 6) *words(0x10000020u) ^= 4;
        memcpy(original, rom, ROM_SIZE);
        ImePlatform p = {0};
        const char *error = NULL;
        CHECK(!ime_platform_open(&p, &losses, lost, &error));
        CHECK(error && p.opened && !p.ready && !p.hooks && !publish_calls);
        unchanged();
    }
    seed(profile);
    ImePlatform p = {0};
    const char *error = NULL;
    CHECK(!ime_platform_open(NULL, &losses, lost, &error) && error);
    CHECK(!ime_platform_open(&p, &losses, NULL, &error) && error);
    unchanged();
}

static void test_fingerprints(const Native *profile) {
    uintptr_t addresses[19];
    unsigned count = 0;
    for (unsigned i = 0; i < 3; ++i)
        for (unsigned j = 0; j < 4; ++j)
            addresses[count++] = profile->functions[i].address + j * 4;
    addresses[count++] = profile->event + 8;
    addresses[count++] = profile->event + 12;
    addresses[count++] = profile->rollback + 8;
    addresses[count++] = profile->rollback + 12;
    addresses[count++] = profile->d2 + 4;
    addresses[count++] = profile->entry + 4;
    addresses[count++] = profile->ml_entry + 4;
    for (unsigned i = 0; i < count; ++i) {
        seed(profile);
        *words(addresses[i]) ^= 1;
        memcpy(original, rom, ROM_SIZE);
        ImePlatform p = {0};
        const char *error = NULL;
        CHECK(!ime_platform_open(&p, &losses, lost, &error));
        CHECK(error && !p.ready && !p.hooks && !publish_calls);
        unchanged();
    }
}

static void test_conflicts(const Native *profile) {
    uintptr_t addresses[] = {profile->event, profile->event + 4,
                             profile->rollback, profile->rollback + 4};
    for (unsigned i = 0; i < 4; ++i) {
        seed(profile);
        *words(addresses[i]) ^= 1;
        memcpy(original, rom, ROM_SIZE);
        ImePlatform p = {0};
        const char *error = NULL;
        CHECK(!ime_platform_open(&p, &losses, lost, &error));
        CHECK(error && !p.ready && !p.hooks && !publish_calls);
        unchanged();
        *words(addresses[i]) ^= 1;
        memcpy(original, rom, ROM_SIZE);
        CHECK(!ime_platform_open(&p, &losses, lost, &error));
        CHECK(error && !p.ready && !publish_calls);
        unchanged();
    }
    for (unsigned i = 1; i <= 2; ++i) {
        seed(profile);
        fail_publish = i;
        ImePlatform p = {0};
        const char *error = NULL;
        CHECK(!ime_platform_open(&p, &losses, lost, &error));
        CHECK(error && !p.ready && p.hooks == (i == 2 ? 1u : 0u));
        if (i == 2) {
            CHECK(words(profile->event)[0] == JUMP);
            CHECK(words(profile->event)[1] == (uint32_t)(uintptr_t)ime_event_entry);
            memcpy((char *)original + (profile->event - ROM_ADDRESS), words(profile->event), 8);
        }
        unchanged();
        fail_publish = 0;
        CHECK(!ime_platform_open(&p, &losses, lost, &error));
        CHECK(error && !p.ready && publish_calls == i);
        unchanged();
    }
}

static void open_mock(ImePlatform *p, const Native *profile) {
    seed(profile);
    memset(p, 0, sizeof(*p));
    const char *error = NULL;
    CHECK(ime_platform_open(p, &losses, lost, &error));
    check_hooks(p);
    platform = p;
    p->get_root = get_root;
    p->get_focus = get_focus;
    p->dispatch = dispatch;
    p->handle_event = handle_event;
    p->rollback = rollback;
    memset(editor, 0, sizeof(editor));
    memset(other_editor, 0, sizeof(other_editor));
    memset(entry, 0, sizeof(entry));
    *words((uintptr_t)editor) = profile->d2;
    *words((uintptr_t)other_editor) = profile->d2;
    pointer(editor, 0x64, &options);
    pointer(other_editor, 0x64, &options);
    pointer(entry, 0xd8, editor);
    options[0] = 0;
    live_root = &root;
    live_focus = editor;
    change_epoch = false;
    dispatch_mode = ACCEPT;
    document[0] = 'a';
    document[1] = 0;
    document_length = saved_length = 1;
    memset(undo, 0, 0x1000);
    pointer(undo, 0x14, editor);
    inner_result = IME_SUBMIT_FAILED;
}

static void test_target(const Native *profile) {
    ImePlatform p;
    open_mock(&p, profile);
    ImeTarget target;
    CHECK(ime_platform_target(&p, &target));
    CHECK(target.root == &root && target.focus == editor && target.editor == editor);
    CHECK(target.epoch == p.epoch);
    CHECK(!ime_platform_target(NULL, &target) && !ime_platform_target(&p, NULL));
    uint32_t vtables[] = {profile->entry, profile->ml_entry};
    for (unsigned i = 0; i < 2; ++i) {
        *words((uintptr_t)entry) = vtables[i];
        live_focus = entry;
        CHECK(ime_platform_target(&p, &target));
        CHECK(target.focus == entry && target.editor == editor);
    }
    *words((uintptr_t)entry) = 0;
    CHECK(!ime_platform_target(&p, &target));
    *words((uintptr_t)entry) = profile->entry;
    pointer(entry, 0xd8, NULL);
    CHECK(!ime_platform_target(&p, &target));
    pointer(entry, 0xd8, editor);
    *words((uintptr_t)editor) = profile->entry;
    CHECK(!ime_platform_target(&p, &target));
    *words((uintptr_t)editor) = profile->d2;
    live_focus = editor;
    options[0] = 1;
    CHECK(!ime_platform_target(&p, &target));
    options[0] = -1;
    CHECK(!ime_platform_target(&p, &target));
    options[0] = 0;
    options[1] = 1;
    CHECK(!ime_platform_target(&p, &target));
    options[1] = 0;
    pointer(editor, 0x64, NULL);
    CHECK(!ime_platform_target(&p, &target));
    pointer(editor, 0x64, &options);
    live_root = NULL;
    CHECK(!ime_platform_target(&p, &target));
    live_root = &root;
    live_focus = NULL;
    CHECK(!ime_platform_target(&p, &target));
    live_focus = editor;
    change_epoch = true;
    CHECK(!ime_platform_target(&p, &target));
    change_epoch = false;
    CHECK(ime_platform_target(&p, &target));
    ime_platform_watch(&p, &target);
    CHECK(p.watched == editor);
    --target.epoch;
    ime_platform_watch(&p, &target);
    CHECK(!p.watched);
    ime_platform_watch(&p, NULL);
    CHECK(!p.watched);
}

static void test_status(const Native *profile) {
    ImePlatform p;
    open_mock(&p, profile);
    uintptr_t slot = profile == &cas ? 0x113d0eccu : 0x113676ccu;
    void *page = (void *)(slot & ~(uintptr_t)0xfff);
    CHECK(mmap(page, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS |
               MAP_FIXED_NOREPLACE, -1, 0) == page);
    unsigned x, y;
    CHECK(!ime_platform_status(&p, &x, &y));
    uint32_t *app = words(0x10bea000u), *icon = words(0x10beb000u), *bar = words(0x10bec000u);
    *words(slot) = (uintptr_t)app;
    CHECK(!ime_platform_chinese(&p));
    app[0x700 / 4] = 1;
    CHECK(ime_platform_chinese(&p));
    CHECK(!ime_platform_status(&p, &x, &y));
    app[0x6cc / 4] = (uintptr_t)icon;
    icon[0] = profile == &cas ? 0x10bd1e84u : 0x10b6942cu;
    icon[1] = 4;
    icon[2] = 2;
    icon[3] = icon[4] = 18;
    icon[0x28 / 4] = (uintptr_t)bar;
    icon[0xf0 / 4] = 0x13c;
    icon[0xf4 / 4] = 0x73797374;
    bar[1] = 280;
    CHECK(ime_platform_status(&p, &x, &y) && x == 284 && y == 2);
    bar[1] = 0;
    bar[2] = 1;
    icon[1] = 258;
    icon[0xf0 / 4] = 0x19a;
    CHECK(ime_platform_status(&p, &x, &y) && x == 258 && y == 3);
    icon[0xf0 / 4] = 0x62;
    CHECK(!ime_platform_status(&p, &x, &y));
    icon[0xf0 / 4] = 0x19b;
    icon[1] = 303;
    CHECK(!ime_platform_status(&p, &x, &y));
    CHECK(!munmap(page, 4096));
}

static void expect_document(unsigned copies, bool nested) {
    CHECK(document_length == 1 + copies * 2 + (nested ? 1u : 0u));
    CHECK(document[0] == 'a');
    for (unsigned i = 0; i < copies; ++i)
        CHECK(memcmp(document + 1 + i * 2, candidate, 2 * sizeof(uint16_t)) == 0);
    if (nested) CHECK(document[document_length - 1] == 'x');
    CHECK(document[document_length] == 0);
}

static void test_submit(const Native *profile) {
    for (unsigned mode = ACCEPT; mode <= REENTER; ++mode) {
        ImePlatform p;
        open_mock(&p, profile);
        CHECK(ime_platform_target(&p, &submitted));
        ime_platform_watch(&p, &submitted);
        dispatch_mode = mode;
        ImeSubmitResult result = ime_platform_submit(&p, &submitted, candidate);
        if (mode == ACCEPT) CHECK(result == IME_SUBMIT_OK);
        else if (mode == IGNORE || mode == UNHANDLED || mode == REJECT)
            CHECK(result == IME_SUBMIT_FAILED);
        else CHECK(result == IME_SUBMIT_LOST);
        unsigned copies = mode == IGNORE || mode == UNHANDLED || mode == REJECT || mode == LOSE
            ? 0 : mode == DUPLICATE ? 2 : 1;
        expect_document(copies, mode == NESTED_EDIT);
        CHECK(!p.active && !p.expected_editor && !p.expected_event && !p.depth);
        CHECK(rollbacks == (mode == REJECT ? 1u : 0u));
        CHECK(losses == (mode == LOSE ? 1u : 0u));
        if (mode == LOSE) CHECK(p.epoch == submitted.epoch + 1 && !p.watched);
        if (mode == REENTER) CHECK(inner_result == IME_SUBMIT_LOST);
    }
    ImePlatform p;
    open_mock(&p, profile);
    CHECK(ime_platform_target(&p, &submitted));
    CHECK(ime_platform_submit(NULL, &submitted, candidate) == IME_SUBMIT_FAILED);
    CHECK(ime_platform_submit(&p, NULL, candidate) == IME_SUBMIT_FAILED);
    CHECK(ime_platform_submit(&p, &submitted, NULL) == IME_SUBMIT_FAILED);
    *(unsigned *)((char *)editor + 0x110) = 1;
    CHECK(ime_platform_submit(&p, &submitted, candidate) == IME_SUBMIT_FAILED);
    *(unsigned *)((char *)editor + 0x110) = 0;
    ImeTarget stale = submitted;
    ++stale.epoch;
    CHECK(ime_platform_submit(&p, &stale, candidate) == IME_SUBMIT_LOST);
    stale = submitted;
    stale.editor = other_editor;
    CHECK(ime_platform_submit(&p, &stale, candidate) == IME_SUBMIT_LOST);
    stale = submitted;
    stale.focus = entry;
    CHECK(ime_platform_submit(&p, &stale, candidate) == IME_SUBMIT_LOST);
    stale = submitted;
    stale.root = &other_root;
    CHECK(ime_platform_submit(&p, &stale, candidate) == IME_SUBMIT_LOST);
    options[0] = 1;
    CHECK(ime_platform_submit(&p, &submitted, candidate) == IME_SUBMIT_LOST);
    options[0] = 0;
    words(profile->rollback)[0] ^= 1;
    CHECK(ime_platform_submit(&p, &submitted, candidate) == IME_SUBMIT_LOST);
    expect_document(0, false);
}

static void test_loss(const Native *profile) {
    ImePlatform p;
    open_mock(&p, profile);
    ImeTarget target;
    CHECK(ime_platform_target(&p, &target));
    ime_platform_watch(&p, &target);
    uint32_t event[14] = {0x51};
    ime_platform_event(other_editor, event);
    CHECK(!losses && p.watched == editor && p.epoch == target.epoch);
    ime_platform_watch(&p, NULL);
    ime_platform_event(editor, event);
    CHECK(!losses && p.epoch == target.epoch);
    ime_platform_watch(&p, &target);
    event[0] = 0x20;
    ime_platform_event(editor, event);
    CHECK(!losses && p.watched == editor);
    event[0] = 0x51;
    ime_platform_event(editor, event);
    CHECK(losses == 1 && !p.watched && p.epoch == target.epoch + 1);
    ime_platform_event(editor, event);
    CHECK(losses == 1);
    CHECK(ime_platform_target(&p, &target));
    ime_platform_watch(&p, &target);
    event[0] = 0x4f;
    ime_platform_event(editor, event);
    CHECK(losses == 2 && !p.watched && p.epoch == target.epoch + 1);
    expect_document(0, false);
}

int main(void) {
    CHECK((uintptr_t)ime_event_entry <= UINT32_MAX);
    CHECK((uintptr_t)ime_rollback_entry <= UINT32_MAX);
    CHECK((uintptr_t)candidate <= UINT32_MAX);
    rom = mmap((void *)(uintptr_t)ROM_ADDRESS, ROM_SIZE, PROT_READ | PROT_WRITE,
               MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    CHECK(rom == (void *)(uintptr_t)ROM_ADDRESS);
    original = malloc(ROM_SIZE);
    CHECK(original);
    /* The OS's 32-bit undo pointer overlaps its count on a 64-bit host. */
    uintptr_t undo_address = sizeof(void *) == 8 ? UINT64_C(0x110000000) : 0x11000000u;
    undo = mmap((void *)undo_address, 0x1000, PROT_READ | PROT_WRITE,
                MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    CHECK(undo == (void *)undo_address);
    const Native *profiles[] = {&cas, &noncas};
    for (unsigned i = 0; i < sizeof(profiles) / sizeof(profiles[0]); ++i) {
        test_open(profiles[i]);
        test_glyphs(profiles[i]);
        test_clipboard(profiles[i]);
        test_unsupported(profiles[i]);
        test_fingerprints(profiles[i]);
        test_conflicts(profiles[i]);
        test_target(profiles[i]);
        test_status(profiles[i]);
        test_submit(profiles[i]);
        test_loss(profiles[i]);
    }
    CHECK(munmap(undo, 0x1000) == 0);
    CHECK(munmap(rom, ROM_SIZE) == 0);
    free(original);
    puts("pinyin native platform tests passed");
    return 0;
}
