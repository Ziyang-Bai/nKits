#ifndef NEDIT_IME_UI_H
#define NEDIT_IME_UI_H

#include "ime.h"
#include "common/draw.h"

#define NEDIT_COMPOSITION_Y (UI_HEIGHT - 2 * UI_TABLE_ROW_HEIGHT)

static inline bool ime_ui_active(const ImeView *view) {
    return view && (view->preedit[0] || view->count);
}

void ime_ui_draw(Gc gc, const ImeView *view);

#endif
