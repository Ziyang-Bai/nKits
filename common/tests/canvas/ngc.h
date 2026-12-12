#ifndef NKITS_CANVAS_TEST_NGC_H
#define NKITS_CANVAS_TEST_NGC_H

#include <stdint.h>
#include <libndls.h>

typedef void **Gc;
typedef enum { Regular9 = 9, Regular10 = 10, Regular11 = 11, Bold12 = 268 } gui_gc_Font;
typedef enum { GC_SM_NORMAL = 1, GC_SM_BASELINE = 16, GC_SM_MIDDLE = 48, GC_SM_TOP = 64 } gui_gc_StringMode;
typedef enum { GC_CRO_SET = 0 } gui_gc_ClipRectOp;
Gc gui_gc_global_GC(void);
int gui_gc_begin(Gc gc);
void gui_gc_finish(Gc gc);
Gc gui_gc_copy(Gc gc, int width, int height);
void gui_gc_free(Gc gc);
void gui_gc_setRegion(Gc gc, int x, int y, int width, int height,
                      int sx, int sy, int sw, int sh);
void gui_gc_setFont(Gc gc, gui_gc_Font font);
void gui_gc_setColorRGB(Gc gc, int red, int green, int blue);
void gui_gc_drawString(Gc gc, char *text, int x, int y, gui_gc_StringMode mode);
void gui_gc_fillRect(Gc gc, int x, int y, int width, int height);
void gui_gc_clipRect(Gc gc, int x, int y, int width, int height, gui_gc_ClipRectOp op);
int gui_gc_getFontHeight(Gc gc, gui_gc_Font font);
int gui_gc_getStringSmallHeight(Gc gc, gui_gc_Font font, char *text, int start, int length);
int gui_gc_getCharWidth(Gc gc, gui_gc_Font font, short value);
int gui_gc_getStringWidth(Gc gc, gui_gc_Font font, char *text, int start, int length);

#endif
