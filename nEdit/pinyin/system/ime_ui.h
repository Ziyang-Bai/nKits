#ifndef NEDIT_PINYIN_SYSTEM_UI_H
#define NEDIT_PINYIN_SYSTEM_UI_H

#include "common/ui.h"
#include "nEdit/src/ime.h"

typedef struct {
    unsigned x, y, width, height;
    bool visible, backed;
} ImeLayer;

typedef struct ImeUi {
    UiCanvas canvas;
    Gc source;
    UiGcSetPort set_port;
    uint16_t *pixels;
    ImeLayer panel, status;
    bool chinese, full, width_hint;
    uint32_t hint_started;
    int (*begin)(Gc);
    void (*finish)(Gc);
    void (*font)(Gc, gui_gc_Font);
    void (*color)(Gc, int, int, int);
    void (*fill)(Gc, int, int, int, int);
    void (*draw)(Gc, char *, int, int, gui_gc_StringMode);
    void (*clip)(Gc, int, int, int, int, gui_gc_ClipRectOp);
    int (*format)(char *, size_t, const char *, ...);
} ImeUi;

bool ime_ui_open(ImeUi *ui);
void ime_ui_close(ImeUi *ui);
void ime_ui_draw(ImeUi *ui, const ImeView *view);
void ime_ui_clipboard(ImeUi *ui, const char *line, UiLanguage language, unsigned index,
                      unsigned count, size_t page, size_t pages);
void ime_ui_symbols(ImeUi *ui, bool chinese, bool full, unsigned selected);
void ime_ui_status(ImeUi *ui, unsigned x, unsigned y, bool chinese, bool full, bool width_hint);
void ime_ui_clear(ImeUi *ui);
void ime_ui_restore(ImeUi *ui);
void ime_ui_paint(ImeUi *ui);

#endif
