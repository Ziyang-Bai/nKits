#ifndef NEDIT_INPUT_H
#define NEDIT_INPUT_H

#include <stdint.h>

typedef enum {
    INPUT_NONE,
    INPUT_LEFT,
    INPUT_RIGHT,
    INPUT_UP,
    INPUT_DOWN,
    INPUT_PAGE_UP,
    INPUT_PAGE_DOWN,
    INPUT_HOME,
    INPUT_NEW,
    INPUT_END,
    INPUT_DOCUMENT_HOME,
    INPUT_DOCUMENT_END,
    INPUT_OPEN,
    INPUT_SAVE,
    INPUT_SAVE_AS,
    INPUT_RELOAD,
    INPUT_GOTO,
    INPUT_NEWLINE,
    INPUT_TAB,
    INPUT_CAPS_LOCK,
    INPUT_STICKY_KEYS,
    INPUT_BACKSPACE,
    INPUT_DELETE,
    INPUT_SYMBOLS,
    INPUT_MENU,
    INPUT_EXIT,
    INPUT_CHARACTER,
    INPUT_IME_NEXT,
    INPUT_SETTINGS,
    INPUT_REOPEN_ENCODING,
    INPUT_SAVE_ENCODING
} InputAction;

typedef struct {
    InputAction action;
    uint32_t character;
} InputEvent;

InputEvent input_read(void);
void input_wait(void);

#endif
