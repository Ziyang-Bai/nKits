#include "ime_ui.h"
#include "common/ui.h"
#include <stdio.h>

static void text(Gc gc, const char *value, int x, int y, int rgb) {
    ui_draw_row_text(gc, value, x, y + 2, UI_WIDTH - x - 6, Regular11, rgb);
}

void ime_ui_draw(Gc gc, const ImeView *view) {
    const UiTheme *theme = &ui_themes[0];
    char label[160];
    ui_fill(gc, 0, NEDIT_COMPOSITION_Y, UI_WIDTH, UI_FOOTER_Y - NEDIT_COMPOSITION_Y, theme->bg);
    ui_fill(gc, 0, NEDIT_COMPOSITION_Y, UI_WIDTH, 1, theme->accent);
    gui_gc_clipRect(gc, 0, NEDIT_COMPOSITION_Y, UI_WIDTH,
                    UI_FOOTER_Y - NEDIT_COMPOSITION_Y, GC_CRO_SET);
    snprintf(label, sizeof(label), ui_text("Pinyin: %s  %lu/%lu", "拼音：%s　%lu/%lu", "Pinyin: %s  %lu/%lu"), view->preedit,
             (unsigned long)(view->total ? view->page + 1 : 0),
             (unsigned long)((view->total + NEDIT_IME_CANDIDATES - 1) / NEDIT_IME_CANDIDATES));
    text(gc, label, 6, NEDIT_COMPOSITION_Y, theme->accent);
    for (unsigned i = 0; i < view->count; ++i) {
        int y = NEDIT_COMPOSITION_Y + 20 + (int)i * 20;
        bool selected = i == view->selected;
        ui_fill(gc, 0, y, UI_WIDTH, 20, selected ? theme->highlight_bg : theme->bg);
        snprintf(label, sizeof(label), "%u", i + 1);
        text(gc, label, 6, y, theme->muted);
        text(gc, view->candidates[i], 24, y, theme->fg);
    }
    if (!view->count) text(gc, ui_text("No candidates", "无候选字", "Aucun candidat"), 6, NEDIT_COMPOSITION_Y + 20, theme->muted);
    gui_gc_clipRect(gc, 0, 0, UI_WIDTH, UI_HEIGHT, GC_CRO_SET);
}
