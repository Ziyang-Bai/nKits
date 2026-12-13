#include "ime_ui.h"
#include "common/resident.h"

#include <string.h>

#define COMPOSITION_Y (UI_HEIGHT - 40)
#define CANDIDATE_Y (COMPOSITION_Y + 20)
#define CANDIDATE_HEIGHT 20
#define COMPOSITION_START (COMPOSITION_Y * UI_WIDTH)
#define COMPOSITION_PIXELS ((UI_HEIGHT - COMPOSITION_Y) * UI_WIDTH)

/* The unused top of the canvas holds the pixels underneath either overlay. */
_Static_assert(COMPOSITION_PIXELS <= COMPOSITION_START, "candidate backing overlaps pane");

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
    ime_ui_hide(ui);
    ui_canvas_close(&ui->canvas);
    ui->pixels = NULL;
}

void ime_ui_hide(ImeUi *ui) {
    unsigned mask = resident_lock();
    ui->visible = false;
    ui->backed = false;
    resident_unlock(mask);
}

void ime_ui_show(ImeUi *ui) {
    unsigned mask = resident_lock();
    ui->visible = ui->pixels != NULL;
    resident_unlock(mask);
}

void ime_ui_restore(ImeUi *ui) {
    unsigned mask = resident_lock();
    ui->visible = false;
    resident_unlock(mask);
    if (!ui->backed) return;
    volatile uint16_t *target = resident_framebuffer();
    if (!target) return;
    unsigned i = 0;
    for (unsigned y = ui->y; y < ui->y + ui->height; ++y) {
        for (unsigned x = ui->x; x < ui->x + ui->width; ++x, ++i) {
            unsigned at = y * UI_WIDTH + x;
            if (target[at] == ui->pixels[at]) target[at] = ui->pixels[i];
        }
    }
    ui->backed = false;
}

static void draw(ImeUi *ui, const ImeView *view, const char *preview) {
    ime_ui_restore(ui);
    Gc source = ui->source;
    if (!ui->canvas.gc || !source) return;

    ui->x = view ? 0 : UI_WIDTH - 36;
    ui->y = view ? COMPOSITION_Y : UI_HEIGHT - 30;
    ui->width = view ? UI_WIDTH : 36;
    ui->height = UI_HEIGHT - ui->y;
    Gc gc = ui->canvas.gc;
    UiGcState source_state = ui_gc_save(source);
    UiGcState state = ui_gc_save(gc);
    ui->begin(source);
    void *port = source[10];
    ui->begin(gc);
    ui->font(gc, Regular10);
    ui->clip(gc, ui->x, ui->y, ui->width, ui->height, GC_CRO_SET);
    const UiTheme *theme = &ui_themes[0];
    color(ui, theme->bg);
    ui->fill(gc, ui->x, ui->y, ui->width, ui->height);
    color(ui, theme->accent);
    ui->fill(gc, ui->x, ui->y, ui->width, 1);
    if (view) {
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
            text(ui, "无候选字", 6, CANDIDATE_Y, UI_WIDTH - 12, CANDIDATE_HEIGHT,
                 theme->muted);
    } else {
        text(ui, "英", ui->x + 6, ui->y + 2, 26, 26, theme->accent);
    }
    ui->finish(gc);
    ui_gc_restore(gc, &state);
    ui->finish(source);
    ui_gc_restore(source, &source_state);
    ui->set_port(port);
    ime_ui_show(ui);
}

void ime_ui_draw(ImeUi *ui, const ImeView *view) {
    draw(ui, view, NULL);
}

void ime_ui_clipboard(ImeUi *ui, const char *line, UiLanguage language, size_t page, size_t pages) {
    ImeView view = {.page = page, .total = pages};
    view.preedit = ui_text_for(language, "Enter: paste  Del: clear  Esc: cancel",
        "Enter 粘贴  Del 清空  Esc 取消", "Entrée : coller  Suppr : vider  Échap");
    draw(ui, &view, line);
}

void ime_ui_hint(ImeUi *ui, bool chinese) {
    if (chinese) ime_ui_restore(ui);
    else draw(ui, NULL, NULL);
}

void ime_ui_paint(ImeUi *ui) {
    if (!ui->visible) return;
    volatile uint16_t *target = resident_framebuffer();
    if (!target) return;
    unsigned i = 0;
    bool backed = ui->backed;
    for (unsigned y = ui->y; y < ui->y + ui->height; ++y) {
        for (unsigned x = ui->x; x < ui->x + ui->width; ++x, ++i) {
            unsigned at = y * UI_WIDTH + x;
            uint16_t value = target[at];
            if (!backed || value != ui->pixels[at]) ui->pixels[i] = value;
            target[at] = ui->pixels[at];
        }
    }
    ui->backed = true;
}
