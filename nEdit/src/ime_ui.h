#ifndef NEDIT_IME_UI_H
#define NEDIT_IME_UI_H

#include "ime.h"
#include "common/draw.h"

#define NEDIT_COMPOSITION_Y 96
void ime_ui_draw(Gc gc, const ImeView *view);

#endif
