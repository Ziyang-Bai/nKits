#ifndef NUSB_INPUT_H
#define NUSB_INPUT_H

#include "nEdit/src/input.h"

/* The Pinyin module consumes nEdit's InputEvent ABI directly. */
#define INPUT_ENTER INPUT_NEWLINE
#define INPUT_BACK INPUT_EXIT
#define INPUT_REFRESH INPUT_RELOAD
#define INPUT_CATALOG INPUT_SYMBOLS

typedef enum { INPUT_BROWSE, INPUT_EDIT, INPUT_COMPOSING } InputMode;

void input_reset(void);
InputEvent input_poll(InputMode mode);
/* Advance repeat with msc_wait's 32768 Hz ticks, not USB pump polls. */
void input_advance(unsigned ticks);

#endif
