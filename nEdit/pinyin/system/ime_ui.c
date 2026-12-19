#include "ime_ui.h"
#include "common/input_symbols.h"
#include "common/resident.h"

#include <string.h>

#define COMPOSITION_Y (UI_HEIGHT - 40)
#define CANDIDATE_Y (COMPOSITION_Y + 20)
#define CANDIDATE_HEIGHT 20
#define CELL_WIDTH 28u
#define CELL_HEIGHT 19u
#define PANEL_PIXELS (8 * CELL_WIDTH * 5 * CELL_HEIGHT)
#define ICON_SIZE 18u
#define ICON_Y (UI_HEIGHT - 5 * CELL_HEIGHT)

/* The top of the canvas holds the underlay and last painted image. The two
   mode glyphs fit to the left of the widest punctuation panel. */
_Static_assert(2 * (PANEL_PIXELS + ICON_SIZE * ICON_SIZE) <= ICON_Y * UI_WIDTH,
               "overlay backing overlaps pane");
_Static_assert(2 * ICON_SIZE <= (UI_WIDTH - 8 * CELL_WIDTH) / 2, "mode overlaps pane");

static void color(ImeUi *ui, int rgb) {
    ui->color(ui->canvas.gc, (rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255);
}

static void text(ImeUi *ui, const char *value, int x, int y, int width, int height, int rgb) {
    uint16_t line[UI_LINE_UNITS];
    ui_utf8_to_u16(value, line, UI_LINE_UNITS);
    ui->clip(ui->canvas.gc, x, y, width, height, GC_CRO_SET);
    color(ui, rgb);
    ui->draw(ui->canvas.gc, (char *)line, x, y + height / 2, GC_SM_MIDDLE | GC_SM_NORMAL);
}

bool ime_ui_open(ImeUi *ui) {
    memset(ui, 0, sizeof(*ui));
    ui->begin = resident_native(e_gui_gc_begin);
    ui->finish = resident_native(e_gui_gc_finish);
    ui->font = resident_native(e_gui_gc_setFont);
    ui->color = resident_native(e_gui_gc_setColorRGB);
    ui->fill = resident_native(e_gui_gc_fillRect);
    ui->draw = resident_native(e_gui_gc_drawString);
    ui->clip = resident_native(e_gui_gc_clipRect);
    ui->format = resident_native(e_snprintf);
    if (!ui->begin || !ui->finish || !ui->font || !ui->color || !ui->fill ||
        !ui->draw || !ui->clip || !ui->format) return false;
    ui->source = gui_gc_global_GC();
    ui->set_port = ui->source ? ui_gc_port_setter(ui->source) : NULL;
    if (ui->set_port) ui->canvas.gc = ui_gc_copy(ui->source);
    if (ui->canvas.gc) {
        ui->pixels = ui_canvas_pixels(&ui->canvas);
        if (!ui->pixels) ui_canvas_close(&ui->canvas);
    }
    return ui->pixels != NULL;
}

void ime_ui_close(ImeUi *ui) {
    ime_ui_restore(ui);
    ui_canvas_close(&ui->canvas);
    ui->pixels = NULL;
}

/* Replace in place, never revealing the OS between two candidate frames.
   Pixels repainted by the OS while visible become the new underlay. */
static void paint(ImeUi *ui, ImeLayer *layer, unsigned source, unsigned offset) {
    if (!layer->visible && !layer->backed) return;
    volatile uint16_t *target = resident_framebuffer();
    if (!target) return;
    uint16_t *saved = ui->pixels + offset;
    uint16_t *last = saved + layer->width * layer->height;
    bool visible = layer->visible;
    for (unsigned y = 0; y < layer->height; ++y) {
        volatile uint16_t *row = target + (y + layer->y) * UI_WIDTH + layer->x;
        const uint16_t *pixels = ui->pixels + source + y * UI_WIDTH;
        for (unsigned x = 0; x < layer->width; ++x, ++saved, ++last) {
            uint16_t value = row[x];
            if (visible) {
                if (!layer->backed || value != *last) *saved = value;
                if (value != pixels[x]) row[x] = pixels[x];
                if (!layer->backed || *last != pixels[x]) *last = pixels[x];
            } else if (value == *last && value != *saved) row[x] = *saved;
        }
    }
    layer->backed = visible;
}

void ime_ui_paint(ImeUi *ui) {
    if (!ui->pixels) return;
    if (ui->width_hint && (uint32_t)(resident_seconds() - ui->hint_started) >= 2)
        ui->width_hint = false;
    paint(ui, &ui->status, ICON_Y * UI_WIDTH + (ui->width_hint ? ICON_SIZE : 0),
          2 * PANEL_PIXELS);
    paint(ui, &ui->panel, ui->panel.y * UI_WIDTH + ui->panel.x, 0);
}

void ime_ui_clear(ImeUi *ui) {
    ui->panel.visible = false;
    paint(ui, &ui->panel, 0, 0);
}

void ime_ui_restore(ImeUi *ui) {
    ui->status.visible = ui->width_hint = false;
    ui->panel.visible = false;
    ime_ui_paint(ui);
}

typedef struct {
    UiGcState source, canvas;
    void *port;
} Drawing;

static void begin(ImeUi *ui, Drawing *drawing) {
    drawing->source = ui_gc_save(ui->source);
    drawing->canvas = ui_gc_save(ui->canvas.gc);
    ui->begin(ui->source);
    drawing->port = ui->source[10];
    ui->begin(ui->canvas.gc);
    ui->font(ui->canvas.gc, Regular10);
}

static void finish(ImeUi *ui, Drawing *drawing) {
    ui->finish(ui->canvas.gc);
    ui_gc_restore(ui->canvas.gc, &drawing->canvas);
    ui->finish(ui->source);
    ui_gc_restore(ui->source, &drawing->source);
    ui->set_port(drawing->port);
}

void ime_ui_status(ImeUi *ui, unsigned x, unsigned y, bool chinese, bool full, bool width_hint) {
    ImeLayer *status = &ui->status;
    if (status->x != x || status->y != y) {
        status->visible = false;
        paint(ui, status, 0, 2 * PANEL_PIXELS);
        status->x = x;
        status->y = y;
    }
    if (!status->width || ui->chinese != chinese || ui->full != full) {
        const UiTheme *theme = &ui_themes[0];
        Drawing drawing;
        begin(ui, &drawing);
        Gc gc = ui->canvas.gc;
        ui->clip(gc, 0, ICON_Y, 2 * ICON_SIZE, ICON_SIZE, GC_CRO_SET);
        color(ui, full ? theme->accent : theme->bg);
        ui->fill(gc, 0, ICON_Y, 2 * ICON_SIZE, ICON_SIZE);
        int fg = full ? theme->bg : theme->accent;
        text(ui, chinese ? "中" : "英", 1, ICON_Y, ICON_SIZE - 1, ICON_SIZE, fg);
        text(ui, full ? "全" : "半", ICON_SIZE + 1, ICON_Y, ICON_SIZE - 1, ICON_SIZE, fg);
        finish(ui, &drawing);
        ui->chinese = chinese;
        ui->full = full;
        status->width = status->height = ICON_SIZE;
        ui->width_hint = false;
    }
    if (width_hint) {
        ui->hint_started = resident_seconds();
        ui->width_hint = true;
    }
    status->visible = true;
}

static void panel(ImeUi *ui, unsigned width, unsigned height) {
    if (ui->panel.width == width && ui->panel.height == height) return;
    ime_ui_clear(ui);
    ui->panel = (ImeLayer){(UI_WIDTH - width) / 2, UI_HEIGHT - height, width, height, false, false};
}

void ime_ui_symbols(ImeUi *ui, bool chinese, bool full, unsigned selected) {
    unsigned columns = pinyin_symbol_columns(chinese), count = pinyin_symbol_count(chinese);
    panel(ui, columns * CELL_WIDTH, ((count + columns - 1) / columns) * CELL_HEIGHT);
    Drawing drawing;
    begin(ui, &drawing);
    Gc gc = ui->canvas.gc;
    const UiTheme *theme = &ui_themes[0];
    ui->clip(gc, ui->panel.x, ui->panel.y, ui->panel.width, ui->panel.height, GC_CRO_SET);
    color(ui, theme->bg);
    ui->fill(gc, ui->panel.x, ui->panel.y, ui->panel.width, ui->panel.height);
    for (unsigned i = 0; i < count; ++i) {
        unsigned x = ui->panel.x + i % columns * CELL_WIDTH;
        unsigned y = ui->panel.y + i / columns * CELL_HEIGHT;
        uint16_t glyph[] = {pinyin_width(pinyin_symbols(chinese)[i], full), 0};
        ui->clip(gc, x, y, CELL_WIDTH, CELL_HEIGHT, GC_CRO_SET);
        if (i == selected) {
            color(ui, theme->highlight_bg);
            ui->fill(gc, x, y, CELL_WIDTH, CELL_HEIGHT);
        }
        color(ui, i == selected ? theme->highlight_fg : theme->fg);
        ui->draw(gc, (char *)glyph, x + (glyph[0] < 128 ? 10 : 6), y + CELL_HEIGHT / 2,
                 GC_SM_MIDDLE | GC_SM_NORMAL);
    }
    finish(ui, &drawing);
    ui->panel.visible = true;
}

static void draw(ImeUi *ui, const ImeView *view, const char *preview) {
    panel(ui, UI_WIDTH, UI_HEIGHT - COMPOSITION_Y);
    Drawing drawing;
    begin(ui, &drawing);
    Gc gc = ui->canvas.gc;
    ui->clip(gc, 0, COMPOSITION_Y, UI_WIDTH, UI_HEIGHT - COMPOSITION_Y, GC_CRO_SET);
    const UiTheme *theme = &ui_themes[0];
    color(ui, theme->bg);
    ui->fill(gc, 0, COMPOSITION_Y, UI_WIDTH, UI_HEIGHT - COMPOSITION_Y);
    color(ui, theme->accent);
    ui->fill(gc, 0, COMPOSITION_Y, UI_WIDTH, 1);
    char label[32];
    size_t pages = preview ? view->total : view->total / NEDIT_IME_CANDIDATES +
                   (view->total % NEDIT_IME_CANDIDATES != 0);
    ui->format(label, sizeof(label), "%lu/%lu",
               (unsigned long)(view->total ? view->page + 1 : 0), (unsigned long)pages);
    text(ui, view->preedit, 6, COMPOSITION_Y + 2, 222, 16, theme->accent);
    text(ui, label, 234, COMPOSITION_Y + 2, 80, 16, theme->muted);
    for (unsigned i = 0; i < view->count; ++i) {
        int x = i * UI_WIDTH / view->count;
        int width = (i + 1) * UI_WIDTH / view->count - x;
        bool selected = i == view->selected;
        ui->clip(gc, x, CANDIDATE_Y, width, CANDIDATE_HEIGHT, GC_CRO_SET);
        color(ui, selected ? theme->highlight_bg : theme->bg);
        ui->fill(gc, x, CANDIDATE_Y, width, CANDIDATE_HEIGHT);
        char number[] = {(char)('1' + i), '\0'};
        text(ui, number, x + 4, CANDIDATE_Y, 12, CANDIDATE_HEIGHT, theme->muted);
        text(ui, view->candidates[i], x + 18, CANDIDATE_Y, width - 22,
             CANDIDATE_HEIGHT, selected ? theme->highlight_fg : theme->fg);
    }
    if (preview)
        text(ui, preview, 6, CANDIDATE_Y, UI_WIDTH - 12, CANDIDATE_HEIGHT, theme->fg);
    else if (view->preedit[0] && !view->count)
        text(ui, "无候选字", 6, CANDIDATE_Y, UI_WIDTH - 12, CANDIDATE_HEIGHT, theme->muted);
    finish(ui, &drawing);
    ui->panel.visible = true;
}

void ime_ui_draw(ImeUi *ui, const ImeView *view) {
    draw(ui, view, NULL);
}

void ime_ui_clipboard(ImeUi *ui, const char *line, UiLanguage language, unsigned index,
                      unsigned count, size_t page, size_t pages) {
    char title[96];
    ui->format(title, sizeof(title), "%u/%u  %s", index + 1, count,
               ui_text_for(language, "Enter: paste  Del: delete", "Enter 粘贴  Del 删除",
                           "Entrée : coller  Suppr : ôter"));
    ImeView view = {.preedit = title, .page = page, .total = pages};
    draw(ui, &view, line);
}
