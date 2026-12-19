#include "ime_ui.h"
#include "common/ui.h"
#include <stdio.h>

void ime_ui_draw(Gc gc, const ImeView *view) {
    const UiTheme *theme = &ui_themes[0];
    int y = NEDIT_COMPOSITION_Y;
    ui_fill(gc, 0, y, UI_WIDTH, UI_HEIGHT - y, theme->bg);
    ui_fill(gc, 0, y, UI_WIDTH, 1, theme->accent);
    ui_draw_row_text(gc, view->preedit, 6, y + 2, 224, Regular11, theme->accent);
    if (view->total > NEDIT_IME_CANDIDATES) {
        char page[32];
        snprintf(page, sizeof(page), "%lu/%lu", (unsigned long)view->page + 1,
                 (unsigned long)((view->total - 1) / NEDIT_IME_CANDIDATES + 1));
        ui_draw_row_text(gc, page, 236, y + 2, 80, Regular9, theme->muted);
    }
    y += UI_TABLE_ROW_HEIGHT;
    if (!view->count) {
        ui_draw_row_text(gc, ui_text("No candidates", "无候选字", "Aucun candidat"),
                         6, y + 2, UI_WIDTH - 12, Regular10, theme->muted);
        return;
    }

    int cell = UI_WIDTH / (int)view->count;
    uint16_t word[UI_LINE_UNITS];
    int n = ui_utf8_to_u16(view->candidates[view->selected], word, UI_LINE_UNITS);
    gui_gc_setFont(gc, Regular10);
    int width = 20 + gui_gc_getStringWidth(gc, Regular10, (char *)word, 0, n);
    if (width > cell && view->count > 1) {
        cell = (UI_WIDTH - width) / (int)(view->count - 1);
        if (cell < 36) cell = 36; /* Number and one Han character. */
    }
    int x = 0;
    for (unsigned i = 0; i < view->count; ++i) {
        bool selected = i == view->selected;
        int span = selected ? UI_WIDTH - cell * (int)(view->count - 1) : cell;
        char number[] = {(char)('1' + i), 0};
        if (selected) ui_fill(gc, x, y, span, UI_TABLE_ROW_HEIGHT, theme->highlight_bg);
        ui_draw_row_text(gc, number, x + 4, y + 2, 10, Regular9, theme->muted);
        ui_draw_row_text(gc, view->candidates[i], x + 15, y + 2, span - 18, Regular10,
                         selected ? theme->highlight_fg : theme->fg);
        x += span;
    }
}
