#include <ngc.h>
enum { e_realloc, e_snprintf };
void clear_cache(void);
void gui_gc_drawLine(Gc gc, int x, int y, int x2, int y2);

#include "../src/battery.c"
#include "../../common/tests/canvas/keys.h"
#include "files.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

static char root[] = "/tmp/nconfig-battery-XXXXXX";
static Battery *running;
static ResidentTick refresh;
static uint32_t now;
static unsigned mask, errors, lines, movement;
static int command, colors[UI_WIDTH];
static bool rises, falls;
static char reading[96], remaining[96];

const UiTheme ui_themes[3] = {{.accent = 0x005bbb, .muted = 0x777777}};
const char *get_documents_dir(void) { return root; }
const char *ui_text(const char *en, const char *zh, const char *fr) {
    (void)zh; (void)fr;
    return en;
}
void clear_cache(void) {}
unsigned resident_lock(void) { unsigned old = mask; mask |= 0xc0; return old; }
void resident_unlock(unsigned value) { mask = value; }
uint32_t resident_seconds(void) { return now; }
void *resident_native(unsigned id) { return id == e_snprintf ? (void *)snprintf : (void *)realloc; }
void *resident_find(uint32_t id, const char *build, size_t size, const char **error) {
    (void)id; (void)build; (void)size;
    *error = NULL;
    return running;
}
void *resident_install(uint32_t id, const char *build, void *data, size_t size,
                       ResidentTick draw, ResidentEvent event, bool *fresh, const char **error) {
    (void)id; (void)build; (void)size; (void)event;
    *error = NULL;
    *fresh = !running;
    if (*fresh) { running = data; refresh = draw; }
    return running;
}
void nconfig_error(const char *error) { assert(error && *error); ++errors; }
int ui_menu(UiCanvas *canvas, const char *title, const char *const *items, unsigned count, unsigned selected) {
    (void)canvas; (void)title; (void)items; (void)count; (void)selected;
    int next = command;
    command = -1;
    return next;
}
void ui_message(const char *title, const char *body) { (void)title; (void)body; }
void ui_canvas_begin(UiCanvas *canvas) {
    (void)canvas;
    lines = 0;
    movement = 0;
    rises = falls = false;
    reading[0] = remaining[0] = '\0';
    memset(colors, 0, sizeof(colors));
}
void ui_canvas_end(UiCanvas *canvas) { (void)canvas; }
uint16_t *ui_canvas_pixels(const UiCanvas *canvas) { (void)canvas; return NULL; }
void lcd_blit(void *pixels, int mode) { (void)pixels; (void)mode; }
void ui_draw_header(Gc gc, const UiTheme *theme, const char *text) {
    (void)gc; (void)theme; (void)text;
}
void ui_draw_footer(Gc gc, const UiTheme *theme, const char *text) {
    (void)gc; (void)theme; (void)text;
}
int ui_utf8_to_u16(const char *text, uint16_t *out, int capacity) {
    (void)text; (void)out; (void)capacity;
    abort();
}
void ui_draw_row_text(Gc gc, const char *text, int x, int y, int width, gui_gc_Font font, int color) {
    (void)gc; (void)x; (void)y; (void)width; (void)font; (void)color;
    if (!reading[0]) strcpy(reading, text);
    if (y == 49) strcpy(remaining, text);
}
void ui_fill(Gc gc, int x, int y, int width, int height, int color) {
    (void)gc;
    assert(x >= 0 && x + width <= UI_WIDTH && y >= 0 && y + height <= UI_HEIGHT);
    if (y == 157) for (int i = x; i < x + width; ++i) colors[i] = color;
}
void gui_gc_setColorRGB(Gc gc, int red, int green, int blue) {
    (void)gc; (void)red; (void)green; (void)blue;
}
void gui_gc_drawLine(Gc gc, int x, int y, int x2, int y2) {
    (void)gc;
    assert(x >= 0 && x <= x2 && x2 < UI_WIDTH);
    assert(y >= 0 && y < UI_HEIGHT && y2 >= 0 && y2 < UI_HEIGHT);
    if ((unsigned)abs(y2 - y) > movement) movement = abs(y2 - y);
    rises |= y2 < y;
    falls |= y2 > y;
    ++lines;
}

static void panel(int choice) {
    UiCanvas canvas = {0};
    command = choice;
    battery_page(&canvas);
    assert(mask == 0);
}

static void view(bool left) {
    const TestKey keys[] = {{left ? KEY_NSPIRE_LEFT.id : 0, 20}, {KEY_NSPIRE_ESC.id, 20}};
    set_keys(keys, 2);
    panel(0);
    assert(key_index == key_count);
}

static void advance(unsigned seconds, unsigned mv, unsigned mode) {
    now += seconds;
    record(running, (Sample){now, mode && cell_voltage(mv) ? mv : 0,
                             mode, mode == 2 ? 2 : 0, mode == 2 || mode == 3 ? 4842 : 0});
}

static void activation(const Platform *os) {
    const char *error;
    *(uint32_t *)0x10000020 = os->marker;
    os->entry[0] = 0xe92d4070;
    os->entry[1] = 0xe24dd018;
    os->entry[2] = 0;
    running = state = NULL;
    retained = false;
    errors = 0;
    assert(battery_init(&error) && !running);
    panel(1);
    assert(!running && errors == 1);
    os->entry[2] = 0xe28d4004;
    uint32_t *adc = (uint32_t *)os->adc;
    adc[2] = 1;
    adc[4] = 1750;
    adc[9] = 2643;
    adc[12] = 1;
    adc[17] = 6;
    adc[21] = 2919;
    adc[22] = 3894;
    adc[31] = 3000;
    adc[32] = 4000;
    adc[39] = 788;
    adc[59] = 750;
    adc[151] = 1;
    assert(adc_mv(os, 1) == 3461 && adc_mv(os, 6) == 4842);
    adc[151] = 0;
    assert(!adc_mv(os, 1));
    adc[151] = 1;
    adc[21] = 3000;
    adc[22] = 4000;
    adc[39] = 912;
    ((uint32_t *)os->log)[13] = 1;
    *(uint8_t *)os->usb = 2;
    panel(1);
    assert(battery_retained() && running->monitoring && !battery_enabled());
    assert(os->entry[0] == 0xe92d4070);
    assert(battery_set_enabled(true, &error) && os->entry[0] == JUMP);
    assert(previous(state, 0)->mv == 3899);
    now += 59;
    adc[39] = 911;
    assert(!refresh(running) && state->count == 1);
    ++now;
    assert(!refresh(running));
    state = NULL;
    retained = false;
    assert(battery_init(&error) && battery_enabled() && state->count == 2 && !battery_retained());
    assert(battery_set_enabled(false, &error) && os->entry[0] == 0xe92d4070);
    assert(state->monitoring);
    FILE *file = fopen("ndless/nkits/nconfig.cfg.nconfig.tmp", "wb");
    assert(file && !fclose(file));
    panel(1);
    assert(errors == 2 && state->monitoring && state->count == 2);
    assert(!unlink("ndless/nkits/nconfig.cfg.nconfig.tmp"));
}

static void discharge(void) {
    for (unsigned i = 2; i <= 14; ++i) advance(60, 3900 - 4 * i, 1);
    view(false);
    assert(strstr(remaining, "Collecting") && lines == 14);
    for (unsigned i = 15; i <= 20; ++i) advance(60, 3900 - 4 * i, 1);
    view(false);
    assert(strstr(reading, "3820 mV") && strstr(reading, "50%"));
    assert(strstr(remaining, "0 h 40 min") && lines == 20);
    assert(falls && !rises);
    advance(10, 3820, 2);
    view(false);
    assert(strstr(reading, "USB (PC)") && strstr(remaining, "Collecting"));
    advance(10, 3820, 3);
    advance(10, 3820, 1);
    view(true);
    assert(strstr(reading, "Wall adapter") && strstr(remaining, "Collecting"));
    unsigned bands = 0;
    for (int i = 1; i < UI_WIDTH; ++i)
        if (colors[i] && colors[i] != colors[i - 1]) ++bands;
    assert(bands == 4);
    advance(10, 115366, 1);
    view(false);
    assert(!strstr(reading, "%") && strstr(remaining, "—"));
    advance(60, 3800, 0);
    view(false);
    assert(strstr(reading, "No battery") && !strstr(reading, "mV"));
    advance(1, 3800, 6);
    view(false);
    assert(strstr(reading, "Battery check") && strstr(remaining, "—"));
}

static void charging(void) {
    uint32_t *adc = (uint32_t *)state->os->adc;
    adc[21] = 2919;
    adc[22] = 3894;
    adc[39] = 788;
    ((uint32_t *)state->os->log)[13] = 2;
    now += 4 * 3600;
    assert(!refresh(state));
    view(false);
    assert(strstr(reading, "3461 mV") && strstr(reading, "USB (PC)  4842 mV"));
    advance(60, 3471, 2);
    view(false);
    assert(movement <= 2 && strstr(remaining, "Collecting"));
    for (unsigned i = 1; i <= 60; ++i) advance(1, i == 36 ? 4100 : 3461, 2);
    assert(previous(state, 0)->mv == 3461);
    for (unsigned i = 0; i < 12; ++i) advance(60, 3461 + i % 3, 2);
    view(false);
    assert(strstr(remaining, "No clear rise"));
    for (unsigned i = 0; i <= 12; ++i) advance(60, 3461 + i * 3, 2);
    view(false);
    assert(strstr(remaining, "Rising") && strstr(remaining, "+30 mV"));
    for (unsigned i = 1; i <= 12; ++i) advance(60, 3497 - i * 3, 2);
    view(false);
    assert(strstr(remaining, "Falling") && strstr(remaining, "-30 mV"));
    advance(120, 3461, 2);
    view(false);
    assert(strstr(remaining, "Collecting"));
    for (unsigned i = 0; i < 14; ++i) advance(60, i < 7 ? 3461 : 3520, 2);
    view(false);
    assert(strstr(remaining, "No clear rise"));
    record(state, (Sample){++now, 3461, 2, 2, 3900});
    view(false);
    assert(strstr(remaining, "Low USB"));
    advance(1, 3461, 3);
    view(false);
    assert(strstr(remaining, "Collecting"));
}

static void clock_sync(void) {
    advance(4 * 3600, 3780, 2);
    for (unsigned i = 1; i <= 12; ++i) advance(60, 3780 + 3 * i, 2);
    advance(30, 3819, 2);
    --now;
    assert(!refresh(running));
    view(false);
    assert(lines == 12 && strstr(remaining, "Rising") && strstr(remaining, "+30 mV"));

    now -= 3600;
    advance(0, 3819, 2);
    advance(30, 3819, 2);
    view(true);
    assert(lines == 13 && strstr(reading, "-1:00  3816 mV"));
    assert(strstr(remaining, "Rising") && strstr(remaining, "+30 mV"));

    --now;
    advance(0, 3810, 1);
    view(false);
    assert(lines == 13 && strstr(reading, "3810 mV") && strstr(remaining, "Collecting"));
}

static void interruptions(void) {
    advance(4 * 3600, 4150, 1);
    for (unsigned i = 1; i <= 30; ++i) advance(60, 4150 - i * 4, 1);
    assert(!minutes_left(state));
    advance(4 * 3600, 3900, 1);
    for (unsigned i = 1; i <= 30; ++i) advance(60, i < 15 ? 3900 : 3880, 1);
    assert(!minutes_left(state));
    for (unsigned i = 1; i <= 40; ++i) advance(60, 3880 + i, 1);
    assert(!minutes_left(state));
    for (unsigned i = 0; i < 20; ++i) advance(60, 3920 - 3 * i, 1);
    advance(5 * 60, 3830, 1);
    view(false);
    assert(strstr(remaining, "Collecting") && lines == 90);
    now -= 120;
    advance(0, 3820, 1);
    view(false);
    assert(lines == 90 && strstr(reading, "3830 mV") && strstr(remaining, "Collecting"));
    for (unsigned i = 1; i <= 200; ++i) advance(60, 3820, 1);
    view(false);
    assert(strstr(remaining, "Collecting") && lines == SAMPLES - 1);
    for (unsigned i = 1; i <= 180; ++i) advance(60, 3990 - i, 1);
    assert(minutes_left(state));
    advance(1, 0, 1);
    advance(1, 3809, 1);
    assert(!minutes_left(state));
    panel(1);
    assert(!running->monitoring);
    advance(60, 3800, 1);
    assert(!running->count);
}

int main(void) {
    char cwd[FILENAME_MAX], error[FILENAME_MAX + 160];
    assert(getcwd(cwd, sizeof(cwd)) && mkdtemp(root) && !chdir(root));
    assert(mmap((void *)0x10000000u, 0x1400000, PROT_READ | PROT_WRITE,
                MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) == (void *)0x10000000u);
    for (unsigned i = 0; i < sizeof(platforms) / sizeof(platforms[0]); ++i) {
        activation(&platforms[i]);
        discharge();
        charging();
        clock_sync();
        interruptions();
    }
    assert(!munmap((void *)0x10000000u, 0x1400000));
    assert(!chdir(cwd) && files_delete(root, error, sizeof(error)));
    puts("nConfig battery tests passed");
    return 0;
}
