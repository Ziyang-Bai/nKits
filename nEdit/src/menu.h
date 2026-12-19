#ifndef NEDIT_MENU_H
#define NEDIT_MENU_H

#include "common/ui.h"

#include "ui.h"

extern UiCanvas editor_canvas;

#ifdef NEDIT_LEGACY
#include <nspireio/nspireio.h>
#define LEGACY_TEXT_X 36
#define LEGACY_COLUMNS ((UI_WIDTH - LEGACY_TEXT_X) / NIO_CHAR_WIDTH)
void legacy_row(Ui *ui, Editor *editor, size_t line_offset, size_t line_number,
                size_t cursor_line, size_t cursor_column, int y);
#endif

#endif
