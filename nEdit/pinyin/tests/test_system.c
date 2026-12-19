#include "system.h"
#include "ime_platform.h"
#include "ime_ui.h"
#include "common/resident.h"
#include "nEdit/pinyin/engine.h"
#include "resident_build.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include <sys/stat.h>
#include <unistd.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        exit(1); \
    } \
} while (0)

typedef struct {
    uint16_t text[256];
    size_t length;
} Document;

static void *resident_state;
static size_t resident_size;
static uint32_t resident_id;
static char resident_build[65];
static ResidentTick resident_tick;
static ResidentEvent resident_event;
static unsigned allocations, platform_opens, ui_opens, submissions, insertions;
static bool glyphs;
static bool shared;
static char native_clip[PINYIN_CLIPBOARD_BYTES + 1];
static Document documents[2];
static ImeTarget target;
static ImePlatform *platform;
static ImeUi *pane;
static bool lose_on_draw;
static bool editable = true;
static ImeSubmitResult submit_result = IME_SUBMIT_OK;
static char preedit[PINYIN_PREEDIT_SIZE];
static size_t page;
static unsigned selected;
static char choices[NEDIT_IME_CANDIDATES][PINYIN_MAX_LETTERS * 3 + 1];
static unsigned choice_count;
static size_t choice_total;
static char mode[8];
static unsigned symbol;
static bool symbols, full_width, native_chinese;
static char preview[80];
static unsigned held_modifiers;
static char root[] = "/tmp/nedit-ime-XXXXXX";
static bool mismatch, display_available = true, native_available = true;
static jmp_buf exit_target;
static bool expect_exit;
static int exit_status;

int pinyin_module_main(int argc, char **argv);

bool resident_key_down(const t_key *key) {
    return (held_modifiers & key->id) != 0;
}

bool nl_isstartup(void) {
    return false;
}

const char *get_documents_dir(void) {
    return root;
}

void cfg_open_file(const char *path) {
    (void)path;
}

char *cfg_get(const char *key) {
    (void)key;
    return NULL;
}

void cfg_close(void) {
}

int show_msgbox(const char *title, const char *message) {
    (void)title;
    (void)message;
    CHECK(false);
    return 0;
}

void pinyin_module_exit(int status) {
    CHECK(expect_exit);
    exit_status = status;
    longjmp(exit_target, 1);
}

static int module_request(PinyinSystemRequest *request) {
    char argument[80];
    char *args[] = {"nedit-pinyin.tns", argument, NULL};
    CHECK(snprintf(argument, sizeof(argument), "--nkits-system-ime=%llx",
                   (unsigned long long)(uintptr_t)request) < (int)sizeof(argument));
    return pinyin_module_main(2, args);
}

int resident_open(const char *path, int flags, int mode) {
    return open(path, flags, mode);
}

int resident_write(int fd, const void *data, unsigned size) {
    return write(fd, data, size);
}

int resident_close(int fd) {
    return close(fd);
}

int resident_remove(const char *path) {
    return remove(path);
}

int resident_rename(const char *from, const char *to) {
    return rename(from, to);
}

void *resident_find(uint32_t id, const char *build, size_t size, const char **error) {
    *error = NULL;
    if (!resident_state) return NULL;
    if (mismatch || id != resident_id || size != resident_size || strcmp(build, resident_build)) {
        *error = "Restart calculator to update this program";
        return NULL;
    }
    return resident_state;
}

void *resident_install(uint32_t id, const char *build, void *state, size_t size,
                       ResidentTick tick, ResidentEvent event, bool *fresh,
                       const char **error) {
    *error = NULL;
    *fresh = !resident_state;
    if (*fresh) {
        resident_state = malloc(size);
        CHECK(resident_state != NULL);
        memcpy(resident_state, state, size);
        resident_size = size;
        resident_id = id;
        CHECK(strlen(build) == sizeof(resident_build) - 1);
        strcpy(resident_build, build);
        resident_tick = tick;
        resident_event = event;
        ++allocations;
    } else {
        CHECK(resident_find(id, build, size, error) == resident_state);
    }
    return resident_state;
}

bool ime_platform_open(ImePlatform *value, void *context,
                       void (*lost)(void *), const char **error) {
    *error = NULL;
    if (!native_available) {
        *error = "Native text input unsupported";
        return false;
    }
    value->context = context;
    value->lost = lost;
    platform = value;
    ++platform_opens;
    return true;
}

bool ime_platform_glyphs(ImePlatform *value, bool enabled) {
    CHECK(value == platform);
    glyphs = enabled;
    return true;
}

bool ime_platform_clipboard(ImePlatform *value, bool enabled) {
    CHECK(value == platform);
    shared = enabled;
    return true;
}

bool ime_platform_send(ImePlatform *value, const char *text, size_t length) {
    CHECK(shared && value == platform && length < sizeof(native_clip));
    memcpy(native_clip, text, length);
    native_clip[length] = 0;
    return true;
}

void ime_platform_clear(ImePlatform *value, const char *text, size_t length) {
    CHECK(value == platform);
    if (strlen(native_clip) == length && !memcmp(native_clip, text, length)) native_clip[0] = 0;
}

bool ime_platform_target(ImePlatform *value, ImeTarget *result) {
    (void)value;
    if (!editable) return false;
    *result = target;
    return true;
}

bool ime_platform_chinese(const ImePlatform *value) {
    CHECK(value == platform);
    return native_chinese;
}

bool ime_platform_status(const ImePlatform *value, unsigned *x, unsigned *y) {
    CHECK(value == platform);
    *x = 258;
    *y = 3;
    return true;
}

void ime_platform_watch(ImePlatform *value, const ImeTarget *watched) {
    value->watched = watched ? watched->focus : NULL;
}

ImeSubmitResult ime_platform_submit(ImePlatform *value, const ImeTarget *expected,
                                    const uint16_t *text) {
    (void)value;
    ++submissions;
    if (!editable || expected->root != target.root || expected->focus != target.focus ||
        expected->editor != target.editor || expected->epoch != target.epoch)
        return IME_SUBMIT_LOST;
    if (submit_result != IME_SUBMIT_OK) return submit_result;
    Document *doc = target.editor;
    size_t length = 0;
    while (text[length]) ++length;
    CHECK(doc->length + length < sizeof(doc->text) / sizeof(*doc->text));
    memcpy(doc->text + doc->length, text, (length + 1) * sizeof(*text));
    doc->length += length;
    ++insertions;
    return IME_SUBMIT_OK;
}

bool ime_ui_open(ImeUi *ui) {
    pane = ui;
    ++ui_opens;
    return display_available;
}

void ime_ui_close(ImeUi *ui) {
    ime_ui_restore(ui);
}

void ime_ui_draw(ImeUi *ui, const ImeView *view) {
    char text[sizeof(preedit)];
    CHECK(strlen(view->preedit) < sizeof(preedit));
    strcpy(text, view->preedit);
    if (lose_on_draw) {
        lose_on_draw = false;
        platform->lost(platform->context);
    }
    strcpy(preedit, text);
    page = view->page;
    selected = view->selected;
    choice_count = view->count;
    choice_total = view->total;
    for (unsigned i = 0; i < view->count; ++i) {
        CHECK(strlen(view->candidates[i]) < sizeof(choices[i]));
        strcpy(choices[i], view->candidates[i]);
    }
    ui->panel.visible = true;
}

void ime_ui_clipboard(ImeUi *ui, const char *line, UiLanguage language, unsigned index,
                      unsigned count, size_t current, size_t pages) {
    CHECK(language == UI_FRENCH && index < count && current < pages && strlen(line) < sizeof(preview));
    strcpy(preview, line);
    ui->panel.visible = true;
}

void ime_ui_symbols(ImeUi *ui, bool chinese, bool full, unsigned selected) {
    CHECK(selected < (chinese ? 40u : 11u));
    symbol = selected;
    full_width = full;
    symbols = ui->panel.visible = true;
}

void ime_ui_status(ImeUi *ui, unsigned x, unsigned y, bool chinese, bool full, bool width_hint) {
    CHECK(x == 258 && y == 3);
    (void)width_hint;
    strcpy(mode, chinese ? "中" : "英");
    ui->status.visible = true;
    ui->status.x = x;
    ui->status.y = y;
    full_width = full;
}

void ime_ui_clear(ImeUi *ui) {
    symbols = ui->panel.visible = false;
    preedit[0] = preview[0] = '\0';
}

void ime_ui_restore(ImeUi *ui) {
    ime_ui_clear(ui);
    ui->status.visible = false;
    mode[0] = 0;
}

void ime_ui_paint(ImeUi *ui) {
    (void)ui;
}

static void free_state(void) {
    free(resident_state);
}

static PinyinSystemRequest control(PinyinSystemAction action) {
    PinyinSystemRequest request = {.abi = PINYIN_SYSTEM_ABI, .size = sizeof(request), .action = action};
    CHECK(module_request(&request) == 0);
    CHECK(!request.error[0]);
    return request;
}

static void send_event(unsigned type, unsigned key, unsigned ascii, unsigned modifiers,
                       bool consumed) {
    struct s_ns_event packet, expected;
    memset(&packet, 0xa5, sizeof(packet));
    packet.type = type;
    packet.key = key;
    packet.ascii = ascii;
    packet.modifiers = modifiers;
    packet.click = 0;
    memcpy(&expected, &packet, sizeof(expected));
    if (consumed) expected.type = 0;
    resident_event(resident_state, &packet);
    CHECK(!memcmp(&packet, &expected, sizeof(packet)));
}

static void press(unsigned key, unsigned ascii, unsigned modifiers, bool consumed) {
    send_event(8, key, ascii, modifiers, consumed);
    send_event(16, key, ascii, modifiers, consumed);
}

static void repeat(unsigned key, unsigned ascii, unsigned modifiers) {
    send_event(16, key, ascii, modifiers | 0x20, true);
    send_event(8, key, ascii, modifiers | 0x20, true);
}

static void type_text(const char *text, unsigned modifiers, bool consumed) {
    static const struct { char letter; unsigned key; } keys[] = {
        {'n', 0x43}, {'i', 0x64}, {'h', 0x84}, {'a', 0x66}, {'o', 0x23}, {'l', 0x44}
    };
    while (*text) {
        unsigned char ascii = (unsigned char)*text++;
        unsigned char letter = ascii >= 'A' && ascii <= 'Z' ? ascii + 'a' - 'A' : ascii;
        size_t i;
        for (i = 0; i < sizeof(keys) / sizeof(*keys); ++i)
            if (keys[i].letter == letter) break;
        CHECK(i < sizeof(keys) / sizeof(*keys));
        press(keys[i].key, ascii, modifiers, consumed);
    }
}

static void focus(unsigned index, unsigned epoch) {
    target = (ImeTarget){documents, &documents[index], &documents[index], epoch};
}

static void reset_document(void) {
    control(PINYIN_SYSTEM_SUSPEND);
    memset(documents, 0, sizeof(documents));
    focus(0, 1);
    editable = true;
    submit_result = IME_SUBMIT_OK;
    submissions = insertions = 0;
    control(PINYIN_SYSTEM_RESUME);
}

static void expect_nihao(const Document *doc) {
    static const uint16_t text[] = {0x4f60, 0x597d, 0};
    CHECK(doc->length == 2 && !memcmp(doc->text, text, sizeof(text)));
}

static void test_enabled(void) {
    static PinyinSystemRequest request;
    request = control(PINYIN_SYSTEM_QUERY);
    CHECK(!request.installed && !request.enabled && !allocations && !platform_opens && !ui_opens);
    CHECK(!pinyin_system_retained());
    CHECK(!control(PINYIN_SYSTEM_SUSPEND).installed);
    CHECK(!control(PINYIN_SYSTEM_RESUME).installed);
    CHECK(!control(PINYIN_SYSTEM_DISABLE).installed);
    CHECK(!control(PINYIN_SYSTEM_CONFIGURE).installed);
    CHECK(!allocations && !platform_opens && !ui_opens);
    request.action = PINYIN_SYSTEM_ENABLE;
    expect_exit = true;
    if (!setjmp(exit_target)) {
        module_request(&request);
        CHECK(false);
    }
    expect_exit = false;
    CHECK(exit_status == 0 && request.installed && request.enabled && !request.error[0]);
    CHECK(pinyin_system_retained());
    type_text("nihao", 0, false);
    CHECK(!documents[0].length && !preedit[0]);
    control(PINYIN_SYSTEM_RESUME);
    type_text("nihao", 0, true);
    CHECK(!strcmp(preedit, "ni'hao") && !documents[0].length);
    send_event(0x20, 0, 0, 0, false);
    CHECK(!strcmp(preedit, "ni'hao") && !documents[0].length);
    resident_tick(resident_state);
    press(0x20, 0x20, 0, true);
    expect_nihao(&documents[0]);
    CHECK(submissions == 1 && insertions == 1 && !preedit[0]);
}

static void test_submit_retry(void) {
    reset_document();
    type_text("nihao", 0, true);
    submit_result = IME_SUBMIT_FAILED;
    press(0x20, 0x20, 0, true);
    CHECK(!strcmp(preedit, "ni'hao") && !documents[0].length && submissions == 1);
    submit_result = IME_SUBMIT_OK;
    press(0x20, 0x20, 0, true);
    expect_nihao(&documents[0]);
    CHECK(submissions == 2 && insertions == 1 && !preedit[0]);
    press(0x20, 0x20, 0, false);
    CHECK(submissions == 2 && documents[0].length == 2);
}

static void test_focus(void) {
    reset_document();
    type_text("nihao", 0, true);
    submit_result = IME_SUBMIT_LOST;
    press(0x20, 0x20, 0, true);
    CHECK(!preedit[0] && submissions == 1 && !insertions);
    focus(1, 2);
    submit_result = IME_SUBMIT_OK;
    press(0x20, 0x20, 0, false);
    CHECK(!documents[0].length && !documents[1].length && submissions == 1);
    type_text("nihao", 0, true);
    press(0x20, 0x20, 0, true);
    expect_nihao(&documents[1]);

    reset_document();
    type_text("nihao", 0, true);
    focus(1, 2);
    press(0x20, 0x20, 0, false);
    CHECK(!preedit[0] && !submissions && !documents[1].length);
    type_text("ni", 0, true);
    ++target.epoch;
    press(0x10, 13, 0, false);
    CHECK(!preedit[0] && !submissions && !documents[1].length);

    type_text("nihao", 0, true);
    CHECK(platform->watched == target.focus);
    platform->lost(platform->context);
    focus(0, 3);
    press(0x20, 0x20, 0, false);
    CHECK(!preedit[0] && !submissions && !documents[0].length);
    type_text("nihao", 0, true);
    press(0x20, 0x20, 0, true);
    expect_nihao(&documents[0]);

    reset_document();
    type_text("ni", 0, true);
    send_event(8, 0x37, 0, 0, true);
    focus(1, 2);
    repeat(0x37, 0, 0);
    repeat(0x37, 0, 0);
    send_event(16, 0x37, 0, 0, true);
    CHECK(!preedit[0] && !submissions && !documents[1].length);
    press(0x20, 0x20, 0, false);
    type_text("nihao", 0, true);
    press(0x20, 0x20, 0, true);
    expect_nihao(&documents[1]);

    reset_document();
    type_text("ni", 0, true);
    focus(1, 2);
    send_event(0x20, 0, 0, 0, false);
    CHECK(!preedit[0] && !pane->panel.visible && !submissions);
    CHECK(!documents[0].length && !documents[1].length);
    type_text("nihao", 0, true);
    press(0x20, 0x20, 0, true);
    expect_nihao(&documents[1]);

    reset_document();
    type_text("ni", 0, true);
    editable = false;
    send_event(0x40, 0, 0, 0, false);
    CHECK(!preedit[0] && !pane->panel.visible && !submissions && !documents[0].length);
}

static void test_draw_loss(void) {
    reset_document();
    lose_on_draw = true;
    type_text("n", 0, true);
    CHECK(!preedit[0] && !pane->panel.visible && !submissions);
    focus(1, 2);
    press(0x20, 0x20, 0, false);
    CHECK(!documents[0].length && !documents[1].length && !submissions);
    type_text("nihao", 0, true);
    press(0x20, 0x20, 0, true);
    expect_nihao(&documents[1]);
}

static void test_flag_repeat(void) {
    reset_document();
    type_text("ni", 0, true);
    send_event(8, 0xa7, 0, 0, true);
    CHECK(!strcmp(mode, "英") && pane->status.visible);
    repeat(0xa7, 0, 0);
    repeat(0xa7, 0, 0);
    CHECK(!strcmp(mode, "英") && pane->status.visible);
    type_text("nihao", 0, false);
    CHECK(!strcmp(mode, "英") && !pane->panel.visible);
    CHECK(!preedit[0] && !submissions);
    send_event(16, 0xa7, 0, 0, true);
    press(0xa7, 0, 0, true);
    CHECK(!strcmp(mode, "中") && !pane->panel.visible);
    type_text("nihao", 0, true);
    press(0x20, 0x20, 0, true);
    expect_nihao(&documents[0]);
}

static void test_selection_repeat(void) {
    static const unsigned keys[][2] = {{0x20, 0x20}, {0x10, 13}, {0, 10}};
    size_t i;
    for (i = 0; i < sizeof(keys) / sizeof(*keys); ++i) {
        reset_document();
        type_text("nihao", 0, true);
        send_event(8, keys[i][0], keys[i][1], 0, true);
        repeat(keys[i][0], keys[i][1], 0);
        repeat(keys[i][0], keys[i][1], 0);
        send_event(16, keys[i][0], keys[i][1], 0, true);
        expect_nihao(&documents[0]);
        CHECK(submissions == 1 && insertions == 1 && !preedit[0]);
        press(keys[i][0], keys[i][1], 0, false);
        CHECK(submissions == 1 && documents[0].length == 2);
    }
}

static void test_backspace_repeat(void) {
    reset_document();
    type_text("nihao", 0, true);
    send_event(8, 0x15, 8, 0, true);
    CHECK(!strcmp(preedit, "ni'ha"));
    repeat(0x15, 8, 0);
    CHECK(!strcmp(preedit, "nih"));
    repeat(0x15, 8, 0);
    CHECK(!strcmp(preedit, "ni"));
    send_event(16, 0x15, 8, 0, true);
    press(0x20, 0x20, 0, true);
    CHECK(documents[0].length == 1 && documents[0].text[0] == 0x4f60);
    type_text("n", 0, true);
    send_event(8, 0x15, 8, 0, true);
    CHECK(!preedit[0]);
    repeat(0x15, 8, 0);
    repeat(0x15, 8, 0);
    send_event(16, 0x15, 8, 0, true);
    CHECK(documents[0].length == 1 && documents[0].text[0] == 0x4f60 && submissions == 1);
    press(0x15, 8, 0, false);
}

static void test_candidate_repeat(void) {
    reset_document();
    type_text("ni", 0, true);
    send_event(8, 0x37, 0, 0, true);
    CHECK(page == 0 && selected == 1);
    repeat(0x37, 0, 0);
    CHECK(page == 0 && selected == 2);
    repeat(0x37, 0, 0);
    CHECK(page == 0 && selected == 3);
    send_event(16, 0x37, 0, 0, true);
    send_event(8, 0x17, 0, 0, true);
    CHECK(selected == 2);
    repeat(0x17, 0, 0);
    CHECK(selected == 1);
    send_event(16, 0x17, 0, 0, true);
    press(0x27, 0, 0, true);
    CHECK(page == 1 && selected == 0);
    press(0x07, 0, 0, true);
    CHECK(page == 0 && selected == 0);
    press(0x20, 0x20, 0, true);
    CHECK(documents[0].length == 1 && documents[0].text[0] == 0x4f60 && insertions == 1);
}

static void test_modifiers(void) {
    static const unsigned shortcuts[][2] = {{0xb2, 3}, {0xc5, 22}, {0xc9, 26}};
    size_t i;
    reset_document();
    press(0xab, 0, 3, false);
    type_text("NI", 3, true);
    press(0xab, 0, 0, false);
    type_text("HAO", 0x10, true);
    CHECK(!strcmp(preedit, "ni'hao"));
    press(0x20, 0x20, 0x10, true);
    expect_nihao(&documents[0]);

    for (i = 0; i < sizeof(shortcuts) / sizeof(*shortcuts); ++i) {
        reset_document();
        type_text("nihao", 0, true);
        press(0xaa, 0, 4, false);
        press(shortcuts[i][0], shortcuts[i][1], 4, false);
        CHECK(!preedit[0] && !submissions && !documents[0].length);
        press(0x20, 0x20, 0, false);
    }
    for (i = 0xf1; i <= 0xf4; ++i) {
        reset_document();
        type_text("ni", 0, true);
        press(i, 0, 3, false);
        CHECK(!preedit[0] && !submissions && !documents[0].length);
    }
    reset_document();
    type_text("ni", 0, true);
    press(0x43, 'n', 8, false);
    CHECK(!preedit[0] && !submissions);
    press(0x1a7, 0, 0, false);
}

static void test_releases(void) {
    reset_document();
    send_event(8, 0x43, 'n', 0, true);
    send_event(16, 0xbd, 14, 4, true);
    CHECK(!strcmp(preedit, "n"));
    send_event(16, 0xbd, 14, 4, false);
    press(0x96, 27, 0, true);

    type_text("ni", 0, true);
    send_event(8, 0x37, 0, 0, true);
    send_event(16, 0xf4, 0, 3, true);
    send_event(16, 0xf4, 0, 3, false);
    send_event(8, 0x15, 8, 0, true);
    send_event(16, 0xe3, 0, 4, true);
    send_event(16, 0xe3, 0, 4, false);
    press(0x96, 27, 0, true);

    type_text("nihao", 0, true);
    send_event(8, 0x10, 13, 0, true);
    repeat(0xa6, 0, 4);
    send_event(16, 0xa6, 0, 4, true);
    expect_nihao(&documents[0]);
    CHECK(submissions == 1);
    send_event(16, 0xa6, 0, 4, false);

    send_event(8, 0xa7, 0, 0, true);
    repeat(0xf8, 0, 4);
    send_event(16, 0xf8, 0, 4, true);
    type_text("nihao", 0, false);
    press(0xa7, 0, 0, true);
    type_text("ni", 0, true);
    CHECK(!strcmp(preedit, "ni"));
}

static void test_noneditable(void) {
    reset_document();
    type_text("ni", 0, true);
    editable = false;
    type_text("nihao", 0, false);
    press(0xa7, 0, 0, false);
    press(0x20, 0x20, 0, false);
    CHECK(!preedit[0] && !submissions && !documents[0].length);
    editable = true;
    type_text("nihao", 0, true);
    press(0x20, 0x20, 0, true);
    expect_nihao(&documents[0]);
}

static void test_reload(void) {
    unsigned old_allocations = allocations, old_platform = platform_opens, old_ui = ui_opens;
    reset_document();
    type_text("ni", 0, true);
    CHECK(control(PINYIN_SYSTEM_QUERY).enabled && !strcmp(preedit, "ni") && pane->panel.visible);
    CHECK(allocations == old_allocations && platform_opens == old_platform && ui_opens == old_ui);
    CHECK(control(PINYIN_SYSTEM_SUSPEND).enabled && !preedit[0] && !pane->panel.visible);
    type_text("nihao", 0, false);
    control(PINYIN_SYSTEM_RESUME);
    type_text("nihao", 0, true);
    press(0x20, 0x20, 0, true);
    expect_nihao(&documents[0]);
    CHECK(submissions == 1 && insertions == 1);
}

static void test_disable(void) {
    reset_document();
    type_text("nihao", 0, true);
    PinyinSystemRequest request = control(PINYIN_SYSTEM_DISABLE);
    CHECK(request.installed && !request.enabled && !preedit[0] && !pane->panel.visible);
    CHECK(!glyphs);
    request = control(PINYIN_SYSTEM_QUERY);
    CHECK(request.installed && !request.enabled);
    type_text("nihao", 0, false);
    press(0xa7, 0, 0, false);
    press(0x20, 0x20, 0, false);
    CHECK(!submissions && !documents[0].length);
    CHECK(control(PINYIN_SYSTEM_ENABLE).enabled);
    control(PINYIN_SYSTEM_RESUME);
    type_text("nihao", 0, true);
    press(0x20, 0x20, 0, true);
    expect_nihao(&documents[0]);
    CHECK(!control(PINYIN_SYSTEM_DISABLE).enabled);
    type_text("nihao", 0, false);
    press(0x10, 13, 0, false);
    CHECK(submissions == 1 && documents[0].length == 2);
}

static void test_width(void) {
    control(PINYIN_SYSTEM_ENABLE);
    reset_document();
    type_text("nihao", 0, true);
    send_event(8, 0x20, ' ', 3, true);
    repeat(0x20, ' ', 3);
    send_event(16, 0xcd, 0, 4, true);
    CHECK(full_width && !strcmp(mode, "中") && !strcmp(preedit, "ni'hao"));
    press(0x20, ' ', 0, true);
    expect_nihao(&documents[0]);
    press(0x73, '1', 0, true);
    press(0x20, ' ', 0, true);
    press(0xa7, 0, 0, true);
    CHECK(!strcmp(mode, "英") && full_width);
    type_text("a", 0, true);
    type_text("N", 3, true);
    press(0xa0, ',', 0, true);
    press(0xb2, 3, 4, false);
    press(0x20, ' ', 1, true);
    CHECK(!full_width && !strcmp(mode, "英"));
    type_text("n", 0, false);
    press(0x73, '1', 0, false);
    native_chinese = true;
    type_text("n", 0, true);
    native_chinese = false;
    static const uint16_t expected[] = {0x4f60, 0x597d, 0xff11, 0x3000, 0xff41, 0xff2e, 0xff0c, 'n', 0};
    CHECK(!memcmp(documents[0].text, expected, sizeof(expected)));
    focus(1, 2);
    send_event(0x20, 0, 0, 0, false);
    CHECK(!mode[0] && !pane->status.visible && !documents[1].length);
    press(0xa7, 0, 0, true);
    CHECK(!strcmp(mode, "中") && pane->status.visible);
    platform->lost(platform->context);
    CHECK(!mode[0] && !pane->status.visible);
    editable = false;
    press(0x20, ' ', 3, false);
}

static void test_symbols(void) {
    reset_document();
    press(0x79, 0, 0, false);
    PinyinSystemRequest request = {
        .abi = PINYIN_SYSTEM_ABI, .size = sizeof(request), .action = PINYIN_SYSTEM_CONFIGURE,
        .options = {.punctuation = true}
    };
    CHECK(!module_request(&request) && control(PINYIN_SYSTEM_QUERY).options.punctuation);
    editable = false;
    press(0x79, 0, 0, false);
    editable = true;
    type_text("nihao", 0, true);
    send_event(8, 0x79, 0, 0, true);
    repeat(0x79, 0, 0);
    send_event(16, 0x7b, 0, 4, true);
    expect_nihao(&documents[0]);
    CHECK(symbols && !symbol && !strcmp(mode, "中") && !preedit[0]);
    send_event(8, 0x27, 0, 0, true);
    repeat(0x27, 0, 0);
    send_event(16, 0x27, 0, 0, true);
    CHECK(symbol == 2);
    press(0x37, 0, 0, true);
    CHECK(symbol == 10);
    press(0x17, 0, 0, true);
    press(0x10, 13, 0, true);
    CHECK(!symbols && documents[0].text[2] == 0x3002);
    press(0x79, 0, 0, true);
    press(0xa7, 0, 0, true);
    CHECK(symbols && !symbol && !strcmp(mode, "英"));
    press(0x20, ' ', 0, true);
    CHECK(!symbols && documents[0].text[3] == '?');
    press(0x79, 0, 0, true);
    press(0x20, ' ', 3, true);
    press(0x27, 0, 0, true);
    submit_result = IME_SUBMIT_FAILED;
    press(0, 10, 0, true);
    CHECK(symbols && symbol == 1 && documents[0].length == 4);
    submit_result = IME_SUBMIT_OK;
    press(0, 10, 0, true);
    CHECK(!symbols && documents[0].text[4] == 0xff01);
    press(0x20, ' ', 3, true);
    press(0x79, 0, 0, true);
    press(0x96, 27, 0, true);
    CHECK(!symbols && documents[0].length == 5);
    press(0x79, 0, 0, true);
    press(0x79, 0, 0, true);
    CHECK(!symbols && documents[0].length == 5);
    press(0x79, 0, 0, true);
    focus(1, 2);
    press(0x10, 13, 0, false);
    CHECK(!symbols && !documents[1].length);
    press(0xa7, 0, 0, true);
    press(0x79, 0, 0, true);
    control(PINYIN_SYSTEM_CONFIGURE);
    CHECK(!symbols && !pane->status.visible);
    press(0x79, 0, 0, false);
}

static void choose_nihao(void) {
    for (;;) {
        for (unsigned i = 0; i < choice_count; ++i) {
            if (!strcmp(choices[i], "你好")) {
                press('1' + i, '1' + i, 0, true);
                return;
            }
        }
        CHECK((page + 1) * NEDIT_IME_CANDIDATES < choice_total);
        press(0x27, 0, 0, true);
    }
}

static void test_options(void) {
    reset_document();
    type_text("nh", 0, true);
    CHECK(!choice_count);
    PinyinSystemRequest request = {
        .abi = PINYIN_SYSTEM_ABI, .size = sizeof(request), .action = PINYIN_SYSTEM_CONFIGURE,
        .options = {.abbreviation = true, .fuzzy = PINYIN_FUZZY_N_L}
    };
    CHECK(module_request(&request) == 0 && request.enabled && !preedit[0]);
    PinyinSystemRequest current = control(PINYIN_SYSTEM_QUERY);
    CHECK(current.options.abbreviation && current.options.fuzzy == PINYIN_FUZZY_N_L);
    type_text("nh", 0, true);
    choose_nihao();
    expect_nihao(&documents[0]);
    reset_document();
    type_text("lihao", 0, true);
    choose_nihao();
    expect_nihao(&documents[0]);
    control(PINYIN_SYSTEM_SUSPEND);
    current = control(PINYIN_SYSTEM_RESUME);
    CHECK(current.options.abbreviation && current.options.fuzzy == PINYIN_FUZZY_N_L);
    request.options = (PinyinOptions){0};
    CHECK(module_request(&request) == 0);
    reset_document();
    type_text("nh", 0, true);
    CHECK(!choice_count);
    press(0x96, 27, 0, true);
}

static void test_prediction(void) {
    reset_document();
    PinyinSystemRequest request = {
        .abi = PINYIN_SYSTEM_ABI, .size = sizeof(request), .action = PINYIN_SYSTEM_CONFIGURE,
        .options = {.prediction = true, .typography = true}
    };
    CHECK(!module_request(&request));
    type_text("nihao", 0, true);
    choose_nihao();
    CHECK(!strcmp(preedit, "联想") && choice_count);
    unsigned index = 0;
    while (index < choice_count && strcmp(choices[index], "世界")) ++index;
    CHECK(index < choice_count);
    press('1' + index, '1' + index, 0, true);
    CHECK(documents[0].length == 4 && documents[0].text[2] == 0x4e16 && documents[0].text[3] == 0x754c);
    press(0xa7, 0, 0, true);
    type_text("a", 0, true);
    CHECK(documents[0].length == 6 && documents[0].text[4] == ' ' && documents[0].text[5] == 'a');
    press(0xa7, 0, 0, true);
    type_text("nihao", 0, true);
    choose_nihao();
    press(0x96, 27, 0, true);
    press(0x50, ',', 0, true);
    CHECK(documents[0].length == 10 && documents[0].text[6] == ' ' && documents[0].text[9] == 0xff0c);
    control(PINYIN_SYSTEM_CONFIGURE);
}

static void test_phrases(void) {
    char path[128];
    snprintf(path, sizeof(path), "%s/ndless/nkits/phrases.cfg", root);
    reset_document();
    type_text("nihao", 0, true);
    CHECK(!strcmp(choices[0], "你好"));
    FILE *file = fopen(path, "wb");
    CHECK(file && fputs("nihao\t我的自定义短语\n", file) >= 0 && !fclose(file));
    control(PINYIN_SYSTEM_PHRASES);
    CHECK(!preedit[0]);
    type_text("nihao", 0, true);
    CHECK(!strcmp(choices[0], "我的自定义短语"));
    press(0x20, 0x20, 0, true);
    CHECK(documents[0].length == 7 && documents[0].text[0] == 0x6211);
    CHECK(!unlink(path));
    control(PINYIN_SYSTEM_PHRASES);
    type_text("nihao", 0, true);
    CHECK(!strcmp(choices[0], "你好"));
}

static void test_clipboard(void) {
    char text[] = "0123456789abcde中𐐀\nx";
    PinyinSystemRequest request = {
        .abi = PINYIN_SYSTEM_ABI, .size = sizeof(request), .action = PINYIN_SYSTEM_SEND,
        .clipboard = text, .length = strlen(text), .language = UI_FRENCH
    };
    reset_document();
    press(0xc5, 22, 7, false);
    CHECK(!module_request(&request) && request.enabled);
    CHECK(!shared && !*native_clip);
    memset(text, '!', sizeof(text));
    request.length = PINYIN_CLIPBOARD_BYTES + 1;
    CHECK(module_request(&request) == -1);
    press(0xc5, 22, 4, false);
    editable = false;
    press(0xc5, 22, 7, false);
    editable = true;
    control(PINYIN_SYSTEM_SUSPEND);
    press(0xc5, 22, 7, false);
    control(PINYIN_SYSTEM_RESUME);
    held_modifiers = KEY_NSPIRE_CTRL.id;
    press(0xc5, 22, 4, false);
    held_modifiers |= KEY_NSPIRE_SHIFT.id;
    press(0x42, 'v', 0, true);
    held_modifiers = 0;
    CHECK(!strcmp(preview, "0123456789abcde中") && !submissions);
    press(0x27, 0, 0, true);
    CHECK(!strcmp(preview, "𐐀 x"));
    press(0x07, 0, 0, true);
    CHECK(!strcmp(preview, "0123456789abcde中"));
    press(0x96, 27, 0, true);
    CHECK(!pane->panel.visible && !submissions);
    press(0xc5, 22, 7, true);
    press(0xc5, 22, 4, false);
    CHECK(!pane->panel.visible && !submissions);
    press(0xc5, 22, 7, true);
    focus(1, 2);
    press(0x10, 13, 0, false);
    CHECK(!pane->panel.visible && !submissions);
    press(0x41, 'v', 0, true);
    press(0x41, 'v', 0, true);
    press(0xa7, 0, 0, true);
    CHECK(!strcmp(preview, "0123456789abcde中"));
    submit_result = IME_SUBMIT_FAILED;
    press(0x10, 13, 0, true);
    CHECK(pane->panel.visible && !insertions);
    submit_result = IME_SUBMIT_OK;
    send_event(8, 0x10, 13, 0, true);
    repeat(0x10, 13, 0);
    send_event(16, 0x10, 13, 0, true);
    CHECK(insertions == 1 && documents[1].length == 20 && !pane->panel.visible);
    CHECK(documents[1].text[15] == 0x4e2d && documents[1].text[16] == 0xd801 &&
          documents[1].text[17] == 0xdc00 && documents[1].text[18] == '\n');
    press(0xc5, 22, 7, true);
    press(0x15, 8, 0, true);
    press(0xc5, 22, 7, false);
    CHECK(!pane->panel.visible && insertions == 1);
    request.length = 3;
    CHECK(!module_request(&request));
    control(PINYIN_SYSTEM_DISABLE);
    CHECK(module_request(&request) == -1);
    press(0xc5, 22, 7, false);
    control(PINYIN_SYSTEM_ENABLE);
    control(PINYIN_SYSTEM_RESUME);
    press(0xc5, 22, 7, false);
}

static void test_history(void) {
    reset_document();
    PinyinClipboard history;
    PinyinSystemRequest request = {
        .abi = PINYIN_SYSTEM_ABI, .size = sizeof(request), .action = PINYIN_SYSTEM_READ,
        .history = &history
    };
    CHECK(module_request(&request) == -1);
    request.action = PINYIN_SYSTEM_CONFIGURE;
    request.options.clipboard = true;
    CHECK(!module_request(&request) && shared);
    request.action = PINYIN_SYSTEM_SEND;
    request.language = UI_FRENCH;
    request.clipboard = "nEdit";
    request.length = 5;
    CHECK(!module_request(&request) && !strcmp(native_clip, "nEdit"));
    platform->copied(platform->context, "OS中", 5);
    platform->copied(platform->context, "bad\0text", 8);
    platform->copied(platform->context, "\xe4\xb8", 2);
    platform->copied(platform->context, "abc", PINYIN_CLIPBOARD_BYTES + 1);
    request.action = PINYIN_SYSTEM_READ;
    CHECK(!module_request(&request) && history.count == 2);
    CHECK(!strcmp(history.text[0], "OS中") && !strcmp(history.text[1], "nEdit"));
    char latest[6];
    request.history = NULL;
    request.clipboard = latest;
    request.length = sizeof(latest);
    CHECK(!module_request(&request) && request.length == 5 && !strcmp(latest, "OS中"));
    request.history = &history;
    press(0xc5, 22, 7, true);
    CHECK(!strcmp(preview, "OS中"));
    press(0x37, 0, 0, true);
    CHECK(!strcmp(preview, "nEdit"));
    press(0x10, 13, 0, true);
    CHECK(documents[0].length == 5 && documents[0].text[0] == 'n');
    platform->copied(platform->context, "nEdit", 5);
    CHECK(!module_request(&request) && history.count == 2 && !strcmp(history.text[0], "nEdit"));
    press(0xc5, 22, 7, true);
    press(0x15, 8, 0, true);
    CHECK(!*native_clip && !strcmp(preview, "OS中"));
    press(0xe3, 0, 4, true);
    CHECK(!pane->panel.visible && !module_request(&request) && !history.count);
    for (unsigned i = 0; i <= PINYIN_CLIPBOARD_ITEMS; ++i) {
        char text[] = {(char)('a' + i), 0};
        platform->copied(platform->context, text, 1);
    }
    CHECK(!module_request(&request) && history.count == PINYIN_CLIPBOARD_ITEMS);
    CHECK(!strcmp(history.text[history.count - 1], "b"));
    request.action = PINYIN_SYSTEM_DELETE;
    request.index = history.count;
    CHECK(module_request(&request) == -1);
    request.index = history.count - 2;
    CHECK(!module_request(&request) && !strcmp(history.text[request.index], "b"));
    request.action = PINYIN_SYSTEM_CLEAR;
    CHECK(!module_request(&request) && !history.count);
    platform->copied(platform->context, "secret", 6);
    control(PINYIN_SYSTEM_CONFIGURE);
    CHECK(!shared);
    request.action = PINYIN_SYSTEM_CONFIGURE;
    request.options.clipboard = true;
    CHECK(!module_request(&request) && shared);
    request.action = PINYIN_SYSTEM_READ;
    CHECK(!module_request(&request) && !history.count);
    platform->copied(platform->context, "temporary", 9);
    control(PINYIN_SYSTEM_DISABLE);
    CHECK(!shared);
    request.action = PINYIN_SYSTEM_ENABLE;
    CHECK(!module_request(&request) && shared);
    control(PINYIN_SYSTEM_RESUME);
    request.action = PINYIN_SYSTEM_READ;
    CHECK(!module_request(&request) && !history.count);
    control(PINYIN_SYSTEM_CONFIGURE);
}

static void test_learning(void) {
    reset_document();
    type_text("hao", 0, true);
    CHECK(choice_count >= 2);
    char learned[sizeof(choices[1])];
    strcpy(learned, choices[1]);
    press(0x53, '2', 0, true);
    CHECK(documents[0].length && !preedit[0]);
    control(PINYIN_SYSTEM_SUSPEND);
    memset(pinyin_learning, 0, sizeof(*pinyin_learning));
    control(PINYIN_SYSTEM_RESUME);
    type_text("hao", 0, true);
    CHECK(!strcmp(choices[0], learned));
    press(0x96, 27, 0, true);
    PinyinLearning *resident = pinyin_learning;
    PinyinLearning editor = {0};
    pinyin_learning = &editor;
    pinyin_learning = pinyin_system_learning();
    CHECK(pinyin_learning);
    pinyin_learn(&(PinyinLearned){.phrase = {"nihao", "泥好"}, .boundaries = 2});
    pinyin_learning = resident;
    type_text("nihao", 0, true);
    CHECK(!strcmp(choices[0], "泥好"));
    press(0x96, 27, 0, true);
}

static void test_errors(void) {
    PinyinSystemRequest request = {.abi = PINYIN_SYSTEM_ABI ^ 1, .size = sizeof(request),
                                  .action = PINYIN_SYSTEM_QUERY, .installed = true, .enabled = true};
    CHECK(pinyin_system_request(NULL) == -1);
    CHECK(module_request(&request) == -1 && request.installed && request.enabled && !request.error[0]);
    request.abi = PINYIN_SYSTEM_ABI;
    request.size--;
    CHECK(module_request(&request) == -1 && request.installed && request.enabled && !request.error[0]);
    request.size = sizeof(request);
    request.action = (PinyinSystemAction)99;
    CHECK(module_request(&request) == -1 && strstr(request.error, "action"));
    request.action = PINYIN_SYSTEM_ENABLE;
    mismatch = true;
    unsigned old_allocations = allocations, old_platform = platform_opens, old_ui = ui_opens;
    CHECK(module_request(&request) == -1 && strstr(request.error, "Restart"));
    CHECK(allocations == old_allocations && platform_opens == old_platform && ui_opens == old_ui);
    char error[sizeof(request.error)];
    strcpy(error, request.error);
    mismatch = false;
    control(PINYIN_SYSTEM_QUERY);
    CHECK(!strcmp(request.error, error));
    control(PINYIN_SYSTEM_DISABLE);
    native_available = false;
    CHECK(module_request(&request) == -1 && strstr(request.error, "unsupported"));
    CHECK(request.installed && !request.enabled);
    native_available = true;
    display_available = false;
    CHECK(module_request(&request) == -1 && strstr(request.error, "display"));
    CHECK(request.installed && !request.enabled);
    display_available = true;
    CHECK(control(PINYIN_SYSTEM_ENABLE).enabled);
}

int main(void) {
    CHECK(atexit(free_state) == 0);
    CHECK(mkdtemp(root));
    focus(0, 1);
    test_enabled();
    test_submit_retry();
    test_focus();
    test_draw_loss();
    test_flag_repeat();
    test_selection_repeat();
    test_backspace_repeat();
    test_candidate_repeat();
    test_modifiers();
    test_releases();
    test_noneditable();
    test_reload();
    test_disable();
    test_width();
    test_symbols();
    test_options();
    test_phrases();
    test_clipboard();
    test_history();
    test_prediction();
    test_learning();
    test_errors();
    char directory[128], preferences[128];
    snprintf(directory, sizeof(directory), "%s/ndless", root);
    snprintf(preferences, sizeof(preferences), "%s/ndless/nkits", root);
    CHECK(!unlink(pinyin_learning->path) && !rmdir(preferences) && !rmdir(directory));
    CHECK(!rmdir(root));
    puts("system pinyin tests passed");
    return 0;
}
