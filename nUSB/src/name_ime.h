#ifndef NUSB_NAME_IME_H
#define NUSB_NAME_IME_H

#include "app.h"
#include "nEdit/src/ime.h"

/* The view and its candidates are borrowed only for the draw call. */
void name_ime_run(App *app, const char *program,
                  void (*draw)(void *context, const ImeView *view), void *context);

#endif
