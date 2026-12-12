#include "ui.h"
#include "common/draw.h"
#include "common/ui.h"
#include "resident.h"

#include <string.h>

static Gc source, graphics;
static bool native;
static unsigned mask;
static int (*begin)(Gc);
static void (*finish)(Gc);
static void (*release)(Gc);
static void (*font)(Gc, gui_gc_Font);
static void (*color)(Gc, int, int, int);
static void (*fill)(Gc, int, int, int, int);
static void (*draw)(Gc, char *, int, int, gui_gc_StringMode);
static void (*clip)(Gc, int, int, int, int, gui_gc_ClipRectOp);

void theme_ui_init(void) { source = gui_gc_global_GC(); }

bool theme_ui_open(bool callback) {
    native = callback;
    /* GC calls can change interrupt masks; preserve the event caller's state. */
    unsigned saved = resident_lock();
    resident_unlock(saved);
    UiGcSetPort set_port = source ? ui_gc_port_setter(source) : NULL;
    if (!set_port) {
        resident_unlock(saved);
        return false;
    }
    if (native) {
        Gc (*copy)(Gc, int, int) = resident_native(e_gui_gc_copy);
        void (*region)(Gc, int, int, int, int, int, int, int, int) =
            resident_native(e_gui_gc_setRegion);
        begin = resident_native(e_gui_gc_begin);
        finish = resident_native(e_gui_gc_finish);
        release = resident_native(e_gui_gc_free);
        font = resident_native(e_gui_gc_setFont);
        color = resident_native(e_gui_gc_setColorRGB);
        fill = resident_native(e_gui_gc_fillRect);
        draw = resident_native(e_gui_gc_drawString);
        clip = resident_native(e_gui_gc_clipRect);
        if (!source || !copy || !region || !begin || !finish || !release ||
            !font || !color || !fill || !draw || !clip) {
            resident_unlock(saved);
            return false;
        }
        UiGcState state = ui_gc_save(source);
        begin(source);
        void *port = source[10];
        graphics = copy(source, UI_WIDTH, UI_HEIGHT);
        if (graphics) region(graphics, 0, 0, UI_WIDTH, UI_HEIGHT, 0, 0, UI_WIDTH, UI_HEIGHT);
        finish(source);
        ui_gc_restore(source, &state);
        set_port(port);
    } else {
        graphics = ui_gc_copy(source);
    }
    resident_unlock(saved);
    return graphics != NULL;
}

void theme_ui_close(void) {
    unsigned saved = resident_lock();
    resident_unlock(saved);
    if (native) release(graphics);
    else gui_gc_free(graphics);
    graphics = NULL;
    resident_unlock(saved);
}

void theme_ui_box(int x, int y, int w, int h, uint32_t rgb) {
    if (!native) { ui_fill(graphics, x, y, w, h, rgb); return; }
    color(graphics, (rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255);
    fill(graphics, x, y, w, h);
}

static void text_clip(int x, int width) {
    if (native) clip(graphics, x, 0, width, UI_HEIGHT, GC_CRO_SET);
    else gui_gc_clipRect(graphics, x, 0, width, UI_HEIGHT, GC_CRO_SET);
}

static void row_u16(int x, int y, int width, int height, const uint16_t *line,
                    gui_gc_Font size, int rgb) {
    clip(graphics, x, y, width, height, GC_CRO_SET);
    font(graphics, size);
    color(graphics, (rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255);
    draw(graphics, (char *)line, x, y + height / 2, GC_SM_MIDDLE | GC_SM_NORMAL);
    text_clip(0, UI_WIDTH);
}

static void row_text(int x, int y, int width, int height, const char *s,
                     gui_gc_Font size, int rgb) {
    if (!native) {
        ui_draw_row_text(graphics, s, x, y + 2, width, size, rgb);
        return;
    }
    uint16_t line[UI_LINE_UNITS];
    ui_utf8_to_u16(s, line, UI_LINE_UNITS);
    row_u16(x, y, width, height, line, size, rgb);
}

void theme_ui_clear(const char *title) {
    mask = resident_lock();
    resident_unlock(mask);
    if (native) begin(graphics);
    else gui_gc_begin(graphics);
    text_clip(0, UI_WIDTH);
    if (!native) ui_draw_header(graphics, &ui_themes[0], title);
    else {
        theme_ui_box(0, 0, UI_WIDTH, UI_HEIGHT, ui_themes[0].bg);
        row_text(8, 0, UI_WIDTH - 16, UI_LIST_Y - 2, title, Bold12, ui_themes[0].fg);
    }
}

void theme_ui_text(int x, int y, const char *s, uint32_t rgb) {
    row_text(x, y - 2, 312 - x, UI_ROW_HEIGHT - 1, s, Regular10, rgb);
}

void theme_ui_row(int y, const char *s, bool selected) {
    if (selected) theme_ui_box(4, y - 2, UI_WIDTH - 8, UI_ROW_HEIGHT - 1, ui_themes[0].highlight_bg);
    row_text(10, y - 2, UI_WIDTH - 20, UI_ROW_HEIGHT - 1, s, Regular10,
             selected ? ui_themes[0].highlight_fg : ui_themes[0].fg);
}

void theme_ui_hint(int y, const char *s) {
    const char *tab = strchr(s, '\t');
    if (!tab) {
        row_text(8, y - 2, UI_WIDTH - 16, UI_ROW_HEIGHT - 1, s, Regular9, ui_themes[0].muted);
        return;
    }
    if (!native) {
        ui_draw_table_row(graphics, &ui_themes[0], y, s);
        return;
    }
    uint16_t line[UI_LINE_UNITS];
    ui_utf8_to_u16(s, line, UI_LINE_UNITS);
    uint16_t *value = line;
    while (*value && *value != '\t') ++value;
    if (*value) *value++ = 0;
    else value = NULL;
    row_u16(14, y + 1, 118, UI_TABLE_ROW_HEIGHT - 1, line, Regular9, ui_themes[0].fg);
    if (!value) {
        ui_utf8_to_u16(tab + 1, line, UI_LINE_UNITS);
        value = line;
    }
    row_u16(140, y + 1, 166, UI_TABLE_ROW_HEIGHT - 1, value, Regular9, ui_themes[0].fg);
}

void theme_ui_footer(const char *s) {
    if (!native) ui_draw_footer(graphics, &ui_themes[0], s);
    else row_text(8, UI_FOOTER_Y, UI_WIDTH - 16, UI_HEIGHT - UI_FOOTER_Y,
                  s, Regular9, ui_themes[0].muted);
}

uint16_t *theme_ui_pixels(void) {
    if (native) {
        finish(graphics);
        ui_gc_restore_port(graphics);
    } else ui_gc_finish(graphics);
    resident_unlock(mask);
    /* Same logical RGB565 surface walk as SDK gui_gc_blit_to_screen. */
    void **surface = *(void ***)graphics[9];
    return *(uint16_t **)surface[8];
}
