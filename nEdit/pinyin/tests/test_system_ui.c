#include "ime_ui.h"
#include "common/resident.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        exit(1); \
    } \
} while (0)

#define PIXELS (UI_WIDTH * UI_HEIGHT)

static uint16_t frame[PIXELS], cache[PIXELS], expected[PIXELS];
static uint16_t strings[48][UI_LINE_UNITS], ink;
static unsigned string_count;
static int string_x[48], string_y[48], string_width[48];
static uint32_t seconds;
static bool available = true;
static unsigned begin_count, finish_count, port_count;
static void *active_port;
static int clip_x, clip_y, clip_width, clip_height;

const char *ui_text_for(UiLanguage language, const char *english, const char *chinese, const char *french) {
    return language == UI_CHINESE ? chinese : language == UI_FRENCH ? french : english;
}

uint32_t resident_seconds(void) {
    return seconds;
}

volatile uint16_t *resident_framebuffer(void) {
    return available ? frame : NULL;
}

static int begin(Gc gc) {
    ++begin_count;
    gc[8] = gc[10] = gc[12] = gc[13] = gc[16] = gc[17] = gc;
    int *context = gc[9];
    context[5] = 17;
    context[6] = 23;
    active_port = gc[10];
    return 0;
}

static void finish(Gc gc) {
    ++finish_count;
    gc[8] = gc[12] = gc[13] = gc[16] = gc[17] = gc[9];
    int *context = gc[9];
    context[5] = 31;
    context[6] = 41;
    active_port = gc[10];
}

static void font(Gc gc, gui_gc_Font value) {
    (void)gc;
    CHECK(value == Regular10);
}

static void color(Gc gc, int red, int green, int blue) {
    (void)gc;
    ink = (uint16_t)(((red >> 3) << 11) | ((green >> 2) << 5) | (blue >> 3));
}

static void clip(Gc gc, int x, int y, int width, int height, gui_gc_ClipRectOp op) {
    (void)gc;
    CHECK(op == GC_CRO_SET);
    CHECK(x >= 0 && y >= 0 && x + width <= UI_WIDTH && y + height <= UI_HEIGHT);
    clip_x = x;
    clip_y = y;
    clip_width = width;
    clip_height = height;
}

static void fill(Gc gc, int x, int y, int width, int height) {
    (void)gc;
    CHECK(x >= clip_x && y >= clip_y);
    CHECK(x + width <= clip_x + clip_width && y + height <= clip_y + clip_height);
    for (int row = y; row < y + height; ++row)
        for (int column = x; column < x + width; ++column)
            cache[row * UI_WIDTH + column] = ink;
}

static void text(Gc gc, char *value, int x, int y, gui_gc_StringMode mode) {
    (void)gc;
    CHECK(mode == (GC_SM_MIDDLE | GC_SM_NORMAL));
    CHECK(x >= clip_x && x < clip_x + clip_width && y == clip_y + clip_height / 2);
    CHECK(string_count < sizeof(strings) / sizeof(*strings));
    string_x[string_count] = clip_x;
    string_y[string_count] = clip_y;
    string_width[string_count] = clip_width;
    const uint16_t *line = (const uint16_t *)value;
    cache[y * UI_WIDTH + x] = line[0];
    unsigned i = 0;
    do {
        CHECK(i < UI_LINE_UNITS);
        strings[string_count][i] = line[i];
    } while (line[i++]);
    ++string_count;
}

static void set_port(void *port) {
    ++port_count;
    active_port = port;
}

static bool rendered(const char *value) {
    uint16_t line[UI_LINE_UNITS];
    int length = ui_utf8_to_u16(value, line, UI_LINE_UNITS);
    for (unsigned i = 0; i < string_count; ++i)
        if (!memcmp(strings[i], line, (length + 1) * sizeof(*line))) return true;
    return false;
}

static unsigned overlay(ImeUi *ui) {
    ime_ui_paint(ui);
    CHECK(active_port == ui->source);
    CHECK(begin_count == finish_count && begin_count == 2 * port_count);
    for (unsigned y = 0; y < UI_HEIGHT; ++y) {
        for (unsigned x = 0; x < UI_WIDTH; ++x) {
            unsigned at = y * UI_WIDTH + x;
            bool inside = x >= ui->panel.x && x < ui->panel.x + ui->panel.width &&
                          y >= ui->panel.y && y < ui->panel.y + ui->panel.height;
            CHECK(frame[at] == (inside ? cache[at] : expected[at]));
        }
    }
    return (ui->panel.y + ui->panel.height / 2) * UI_WIDTH + ui->panel.x + 2;
}

static void underlay(ImeUi *ui) {
    unsigned middle = overlay(ui);
    frame[middle] = expected[middle] = 0x4567;
    ime_ui_paint(ui);
    CHECK(frame[middle] == cache[middle]);
    ime_ui_restore(ui);
    CHECK(!memcmp(frame, expected, sizeof(frame)));

    ui->panel.visible = true;
    overlay(ui);
    frame[middle] = expected[middle] = 0x9876;
    ime_ui_restore(ui);
    CHECK(!memcmp(frame, expected, sizeof(frame)));

    ui->panel.visible = true;
    overlay(ui);
    for (unsigned i = 0; i < PIXELS; ++i) frame[i] = expected[i] = 0x2222;
    available = false;
    ime_ui_restore(ui);
    available = true;
    ime_ui_restore(ui);
    ime_ui_paint(ui);
    CHECK(!memcmp(frame, expected, sizeof(frame)));
}

int main(void) {
    void *source[18] = {0}, *canvas[18] = {0};
    int source_context[7] = {0}, canvas_context[7] = {0};
    for (unsigned i = 0; i < 18; ++i) {
        source[i] = source_context;
        canvas[i] = canvas_context;
    }
    void *saved_source[18], *saved_canvas[18];
    memcpy(saved_source, source, sizeof(source));
    memcpy(saved_canvas, canvas, sizeof(canvas));
    ImeUi ui = {0};
    ui.canvas.gc = canvas;
    ui.source = source;
    ui.pixels = cache;
    ui.begin = begin;
    ui.finish = finish;
    ui.font = font;
    ui.color = color;
    ui.clip = clip;
    ui.fill = fill;
    ui.draw = text;
    ui.format = snprintf;
    ui.set_port = set_port;
    for (unsigned i = 0; i < PIXELS; ++i)
        frame[i] = expected[i] = 0x8000u | (i & 0x7fffu);

    ime_ui_status(&ui, 284, 2, true, false, false);
    CHECK(rendered("中") && rendered("半"));
    ime_ui_paint(&ui);
    CHECK(frame[11 * UI_WIDTH + 285] == 0x4e2d);
    seconds = UINT32_MAX;
    ime_ui_status(&ui, 258, 3, false, true, true);
    CHECK(rendered("英") && rendered("全"));
    ime_ui_paint(&ui);
    CHECK(frame[11 * UI_WIDTH + 285] == expected[11 * UI_WIDTH + 285]);
    CHECK(frame[12 * UI_WIDTH + 259] == 0x5168);
    seconds = 0;
    ime_ui_paint(&ui);
    CHECK(frame[12 * UI_WIDTH + 259] == 0x5168);
    seconds = 1;
    ime_ui_paint(&ui);
    CHECK(frame[12 * UI_WIDTH + 259] == 0x82f1);
    ime_ui_restore(&ui);
    CHECK(!memcmp(frame, expected, sizeof(frame)));

    ImeView view = {"nihao", {"你好", "你", "好"}, 3, 0, 0, 3};
    string_count = 0;
    ime_ui_draw(&ui, &view);
    CHECK(!rendered("中") && rendered("nihao") && rendered("你好") && rendered("1/1"));
    CHECK(rendered("1") && rendered("2") && rendered("3") && !rendered("4"));
    CHECK(ui.panel.x == 0 && ui.panel.width == UI_WIDTH);
    CHECK(ui.panel.y >= UI_HEIGHT - 40 && ui.panel.height <= 40);
    for (unsigned i = 0; i < view.count; ++i) {
        unsigned word = 3 + 2 * i;
        CHECK(string_y[word] == string_y[3] && string_y[word] > string_y[0]);
        CHECK(string_width[word] > 0);
        if (i) CHECK(string_x[word] > string_x[word - 2] + string_width[word - 2]);
    }
    underlay(&ui);

    ImeView full = {"shi", {"是", "时", "事", "市", "十"}, 5, 4, 1, 11};
    string_count = 0;
    ime_ui_draw(&ui, &full);
    CHECK(rendered("2/3") && rendered("5") && rendered("十"));
    CHECK(ui.panel.height <= 40 && string_count == 12);
    for (unsigned i = 0; i < full.count; ++i) {
        unsigned word = 3 + 2 * i;
        CHECK(rendered(full.candidates[i]));
        CHECK(string_y[word] == string_y[3]);
        CHECK(string_width[word] > 0);
        CHECK(string_x[word] + string_width[word] <= UI_WIDTH);
        if (i) CHECK(string_x[word] > string_x[word - 2] + string_width[word - 2]);
    }
    CHECK(cache[string_y[3] * UI_WIDTH + 1] !=
          cache[string_y[11] * UI_WIDTH + UI_WIDTH - 1]);
    underlay(&ui);

    ImeView phrase = {"zhonghuarenmingongheguo", {"中华人民共和国"}, 1, 0, 0, 1};
    string_count = 0;
    ime_ui_draw(&ui, &phrase);
    CHECK(rendered(phrase.candidates[0]) && string_width[3] >= UI_WIDTH - 24);
    underlay(&ui);

    string_count = 0;
    ime_ui_clipboard(&ui, "中文 text", UI_CHINESE, 2, 4, 1, 3);
    CHECK(rendered("3/4  Enter 粘贴  Del 删除"));
    CHECK(rendered("中文 text") && rendered("2/3") && !rendered("1") && string_count == 3);
    underlay(&ui);

    ImeView empty = {"zzzz", {0}, 0, 0, 0, 0};
    string_count = 0;
    ime_ui_draw(&ui, &empty);
    CHECK(rendered("zzzz") && rendered("无候选字") && rendered("0/0"));
    CHECK(!rendered("中") && string_count == 3);
    for (unsigned i = 0; i < NEDIT_IME_CANDIDATES; ++i) {
        char number[] = {(char)('1' + i), '\0'};
        CHECK(!rendered(number));
    }
    overlay(&ui);
    unsigned at = (string_y[2] + 10) * UI_WIDTH + 6;
    uint16_t old = frame[at];
    CHECK(old == 0x65e0);
    string_count = 0;
    ime_ui_draw(&ui, &view);
    CHECK(frame[at] == old);
    overlay(&ui);
    CHECK(frame[at] != old);
    available = false;
    ime_ui_restore(&ui);
    available = true;
    ime_ui_paint(&ui);
    CHECK(!memcmp(frame, expected, sizeof(frame)));

    string_count = 0;
    ime_ui_symbols(&ui, true, false, 0);
    CHECK(rendered("，") && rendered("。") && rendered("？") && rendered("》"));
    CHECK(string_y[7] == string_y[0] && string_y[8] > string_y[0]);
    underlay(&ui);
    string_count = 0;
    ime_ui_symbols(&ui, false, false, 0);
    CHECK(rendered("?") && rendered("!") && rendered("°") && !rendered("？"));
    overlay(&ui);
    string_count = 0;
    ime_ui_symbols(&ui, false, true, 1);
    CHECK(rendered("？") && rendered("！") && rendered("°"));
    overlay(&ui);
    ime_ui_status(&ui, 258, 3, true, true, false);
    ime_ui_paint(&ui);
    ime_ui_clear(&ui);
    CHECK(frame[12 * UI_WIDTH + 259] == 0x4e2d);
    ime_ui_restore(&ui);
    CHECK(!memcmp(frame, expected, sizeof(frame)));
    CHECK(begin_count == finish_count && begin_count == 2 * port_count);
    CHECK(active_port == source);
    CHECK(!memcmp(source, saved_source, sizeof(source)));
    CHECK(!memcmp(canvas, saved_canvas, sizeof(canvas)));
    for (unsigned i = 0; i < 7; ++i)
        CHECK(source_context[i] == 0 && canvas_context[i] == 0);

    puts("system pinyin overlay tests passed");
    return 0;
}
