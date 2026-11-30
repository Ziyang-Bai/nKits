#include "common/ui.h"
#include "ThemeEditor/src/ui.h"
#include "common/resident.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    void *words[18];
    union { void *align; unsigned char bytes[64]; } context;
    void *surface[9];
    uint16_t *pixels;
    uint16_t image[320 * 240];
    int region[8], clip[4];
    uint16_t color;
} TestGc;

static TestGc parent;
static Gc global;
static TestGc *copied;
static uintptr_t ops[5];
static uint32_t finish_code[32];
static void *port;
static int screen_port, saved_slots[6];
static unsigned live;
static bool fail_copy, callback;
static int missing_native = -1;
unsigned canvas_irq;

static TestGc *object(Gc gc) { return (TestGc *)gc; }

static void __attribute__((aligned(4))) set_port(void *value) { port = value; }

static void init_gc(TestGc *gc) {
    memset(gc, 0, sizeof(*gc));
    gc->words[0] = ops;
    gc->words[9] = gc->context.bytes;
    gc->pixels = gc->image;
    *(void ***)gc->context.bytes = gc->surface;
    gc->surface[8] = &gc->pixels;
    gc->clip[2] = 320;
    gc->clip[3] = 240;
}

static void corrupt_saved(Gc gc) {
    static const unsigned slots[] = {8, 10, 12, 13, 16, 17};
    for (unsigned i = 0; i < 6; ++i) gc[slots[i]] = &saved_slots[i];
    ((int *)gc[9])[5] = 91;
    ((int *)gc[9])[6] = 73;
}

static int begin_gc(Gc gc) {
    void *previous = port;
    corrupt_saved(gc);
    gc[10] = previous;
    port = gc[9];
    canvas_irq ^= 0xc0u;
    return 0;
}

static void finish_gc(Gc gc) {
    /* Native finish selects the GC again after restoring its old port. */
    port = gc[9];
    void *previous = gc[10];
    corrupt_saved(gc);
    gc[10] = previous;
    canvas_irq ^= 0xc0u;
}

static Gc copy_gc(Gc gc, int width, int height) {
    assert(port == gc[9]);
    assert(width == 320 && height == 240);
    canvas_irq ^= 0x80u;
    if (fail_copy) return NULL;
    TestGc *copy = malloc(sizeof(*copy));
    assert(copy);
    init_gc(copy);
    memcpy(copy->image, object(gc)->image, sizeof(copy->image));
    copied = copy;
    ++live;
    return copy->words;
}

static void region_gc(Gc gc, int x, int y, int w, int h, int sx, int sy, int sw, int sh) {
    int region[] = {x, y, w, h, sx, sy, sw, sh};
    memcpy(object(gc)->region, region, sizeof(region));
    canvas_irq ^= 0x80u;
}

static void free_gc(Gc gc) {
    assert(gc && gc != parent.words && live);
    if (object(gc) == copied) copied = NULL;
    free(gc);
    --live;
    canvas_irq ^= 0xc0u;
}

static void font_gc(Gc gc, gui_gc_Font font) { gc[8] = (void *)(uintptr_t)font; }
static void color_gc(Gc gc, int r, int g, int b) {
    object(gc)->color = (uint16_t)(((r & 248) << 8) | ((g & 252) << 3) | (b >> 3));
}
static void clip_gc(Gc gc, int x, int y, int w, int h, gui_gc_ClipRectOp op) {
    int clip[] = {x, y, w, h};
    assert(op == GC_CRO_SET);
    memcpy(object(gc)->clip, clip, sizeof(clip));
}
static void fill_gc(Gc gc, int x, int y, int w, int h) {
    TestGc *target = object(gc);
    assert(port == gc[9]);
    for (int row = y; row < y + h; ++row)
        for (int col = x; col < x + w; ++col)
            if (row >= 0 && row < 240 && col >= 0 && col < 320 &&
                row >= target->clip[1] && row < target->clip[1] + target->clip[3] &&
                col >= target->clip[0] && col < target->clip[0] + target->clip[2])
                target->image[row * 320 + col] = target->color;
}
static void draw_gc(Gc gc, char *text, int x, int y, gui_gc_StringMode mode) {
    const uint16_t *s = (const uint16_t *)text;
    (void)mode;
    while (*s++) { fill_gc(gc, x, y, 1, 1); x += 6; }
}

Gc gui_gc_global_GC(void) { assert(!callback); return global; }
int gui_gc_begin(Gc gc) { assert(!callback); return begin_gc(gc); }
void gui_gc_finish(Gc gc) { assert(!callback); finish_gc(gc); }
Gc gui_gc_copy(Gc gc, int w, int h) { assert(!callback); return copy_gc(gc, w, h); }
void gui_gc_setRegion(Gc gc, int x, int y, int w, int h, int sx, int sy, int sw, int sh) {
    assert(!callback); region_gc(gc, x, y, w, h, sx, sy, sw, sh);
}
void gui_gc_free(Gc gc) { assert(!callback); free_gc(gc); }
void gui_gc_setFont(Gc gc, gui_gc_Font font) { assert(!callback); font_gc(gc, font); }
void gui_gc_setColorRGB(Gc gc, int r, int g, int b) { assert(!callback); color_gc(gc, r, g, b); }
void gui_gc_clipRect(Gc gc, int x, int y, int w, int h, gui_gc_ClipRectOp op) {
    assert(!callback); clip_gc(gc, x, y, w, h, op);
}
void gui_gc_fillRect(Gc gc, int x, int y, int w, int h) { assert(!callback); fill_gc(gc, x, y, w, h); }
void gui_gc_drawString(Gc gc, char *text, int x, int y, gui_gc_StringMode mode) {
    assert(!callback); draw_gc(gc, text, x, y, mode);
}
int gui_gc_getFontHeight(Gc gc, gui_gc_Font font) { (void)gc; (void)font; return 10; }
int gui_gc_getStringSmallHeight(Gc gc, gui_gc_Font font, char *text, int start, int length) {
    (void)gc; (void)font; (void)text; (void)start; (void)length; return 10;
}
int gui_gc_getCharWidth(Gc gc, gui_gc_Font font, short value) {
    (void)gc; (void)font; (void)value; return 6;
}
int gui_gc_getStringWidth(Gc gc, gui_gc_Font font, char *text, int start, int length) {
    (void)gc; (void)font; (void)text; (void)start; return length * 6;
}
unsigned resident_lock(void) { unsigned saved = canvas_irq; canvas_irq |= 0xc0u; return saved; }
void resident_unlock(unsigned mask) { canvas_irq = mask & 0xc0u; }
void *resident_native(unsigned entry) {
    if ((int)entry == missing_native) return NULL;
    switch (entry) {
        case e_gui_gc_copy: return copy_gc;
        case e_gui_gc_setRegion: return region_gc;
        case e_gui_gc_begin: return begin_gc;
        case e_gui_gc_finish: return finish_gc;
        case e_gui_gc_free: return free_gc;
        case e_gui_gc_setFont: return font_gc;
        case e_gui_gc_setColorRGB: return color_gc;
        case e_gui_gc_fillRect: return fill_gc;
        case e_gui_gc_drawString: return draw_gc;
        case e_gui_gc_clipRect: return clip_gc;
        default: abort();
    }
}

static void parent_unchanged(const UiGcState *saved, void *expected_port, unsigned mask) {
    UiGcState state = ui_gc_save(parent.words);
    assert(!memcmp(saved, &state, sizeof(state)));
    assert(port == expected_port);
    assert(canvas_irq == mask);
    for (unsigned i = 0; i < 320 * 240; ++i) assert(parent.image[i] == (uint16_t)(i * 17u + 3));
}

static void clone_contents(TestGc *gc) {
    static const int region[] = {0, 0, 320, 240, 0, 0, 320, 240};
    assert(gc && live);
    assert(!memcmp(gc->image, parent.image, sizeof(gc->image)));
    assert(!memcmp(gc->region, region, sizeof(region)));
    assert(gc->pixels != parent.pixels);
    gc->image[0] ^= 1;
    assert(gc->image[0] != parent.image[0]);
}

static void failures(void) {
    UiCanvas canvas;
    canvas_irq = 0x80u;
    assert(!ui_canvas_open(&canvas) && !canvas.gc);
    theme_ui_init();
    assert(!theme_ui_open(false));
    assert(!ui_gc_copy(NULL));
    assert(canvas_irq == 0x80u && !live);

    global = parent.words;
    theme_ui_init();
    UiGcState state = ui_gc_save(global);
    assert(!ui_canvas_open(&canvas) && !canvas.gc);
    assert(!theme_ui_open(false));
    parent_unchanged(&state, &screen_port, 0x80u);
    assert(!live);

    intptr_t offset = (intptr_t)(uintptr_t)set_port - (intptr_t)(uintptr_t)&finish_code[1] - 8;
    assert(!(offset & 3) && offset >= -0x2000000 && offset < 0x2000000);
    finish_code[0] = 0xe5900028u;
    finish_code[1] = 0xeb000000u | ((uint32_t)(offset / 4) & 0xffffffu);
    fail_copy = true;
    assert(!ui_canvas_open(&canvas) && !canvas.gc);
    parent_unchanged(&state, &screen_port, 0x80u);
    assert(!theme_ui_open(false));
    parent_unchanged(&state, &screen_port, 0x80u);
    callback = true;
    assert(!theme_ui_open(true));
    parent_unchanged(&state, &screen_port, 0x80u);
    fail_copy = false;
    missing_native = e_gui_gc_copy;
    assert(!theme_ui_open(true));
    parent_unchanged(&state, &screen_port, 0x80u);
    missing_native = -1;
    callback = false;
    assert(!live);
}

static void canvas_case(unsigned mask) {
    canvas_irq = mask;
    UiGcState state = ui_gc_save(global);
    Gc clone = ui_gc_copy(global);
    clone_contents(object(clone));
    canvas_irq = mask; /* The clone primitive leaves IRQ ownership to its caller. */
    parent_unchanged(&state, &screen_port, mask);
    gui_gc_free(clone);
    canvas_irq = mask;

    UiCanvas outer, inner;
    assert(ui_canvas_open(&outer));
    parent_unchanged(&state, &screen_port, mask);
    for (unsigned i = 0; i < 320 * 240; ++i) assert(ui_canvas_pixels(&outer)[i] == 0xffffu);
    for (unsigned i = 0; i < 3; ++i) {
        ui_canvas_begin(&outer);
        assert(outer.gc[10] == &screen_port && port == outer.gc[9]);
        ui_canvas_end(&outer);
        assert(port == &screen_port && canvas_irq == mask);
    }
    ui_canvas_begin(&outer);
    void *outer_port = port;
    unsigned nested_mask = canvas_irq;
    assert(ui_canvas_open(&inner));
    assert(port == outer_port && canvas_irq == nested_mask);
    ui_canvas_begin(&inner);
    assert(inner.gc[10] == outer_port && port == inner.gc[9]);
    ui_canvas_end(&inner);
    assert(port == outer_port && canvas_irq == nested_mask);
    ui_canvas_close(&inner);
    assert(port == outer_port && canvas_irq == nested_mask);
    ui_canvas_end(&outer);
    ui_canvas_close(&outer);
    assert(!outer.gc && !inner.gc && !live);
    parent_unchanged(&state, &screen_port, mask);
}

static void theme_case(bool native, unsigned mask) {
    canvas_irq = mask;
    UiGcState state = ui_gc_save(global);
    callback = native;
    assert(theme_ui_open(native));
    clone_contents(copied);
    parent_unchanged(&state, &screen_port, mask);
    theme_ui_clear("");
    theme_ui_box(5, 40, 3, 2, 0xf80000);
    uint16_t *pixels = theme_ui_pixels();
    assert(pixels == copied->image && pixels[40 * 320 + 5] == 0xf800u);
    assert(pixels[41 * 320 + 7] == 0xf800u);
    assert(pixels[40 * 320 + 4] != 0xf800u && pixels[40 * 320 + 8] != 0xf800u);
    parent_unchanged(&state, &screen_port, mask);
    theme_ui_close();
    assert(!live && !copied);
    parent_unchanged(&state, &screen_port, mask);
    callback = false;
}

int main(void) {
    init_gc(&parent);
    ops[4] = (uintptr_t)finish_code;
    parent.words[8] = &screen_port;
    parent.words[10] = &parent;
    parent.words[12] = parent.surface;
    parent.words[13] = parent.image;
    parent.words[16] = ops;
    parent.words[17] = finish_code;
    ((int *)parent.words[9])[5] = 13;
    ((int *)parent.words[9])[6] = -7;
    for (unsigned i = 0; i < 320 * 240; ++i) parent.image[i] = (uint16_t)(i * 17u + 3);
    port = &screen_port;
    failures();
    const unsigned masks[] = {0, 0x80u, 0xc0u};
    for (unsigned i = 0; i < sizeof(masks) / sizeof(*masks); ++i) {
        canvas_case(masks[i]);
        theme_case(false, masks[i]);
        theme_case(true, masks[i]);
    }
    puts("canvas tests passed");
    return 0;
}
