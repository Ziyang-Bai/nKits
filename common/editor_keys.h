#ifndef NKITS_EDITOR_KEYS_H
#define NKITS_EDITOR_KEYS_H

#include <stdint.h>

enum { EDITOR_CTRL = 1, EDITOR_SHIFT = 2 };

/* Printable keys use their Unicode value. */
enum {
    ED_MODIFIERS = 0x110000, ED_CAPS, ED_EXIT, ED_MENU, ED_HOME,
    ED_LEFT, ED_RIGHT, ED_UP, ED_DOWN, ED_DEL, ED_FLAG,
    ED_CATALOG, ED_PUNCT, ED_PI, ED_TRIG, ED_VAR, ED_NEGATIVE,
    ED_TENX, ED_EEXP
};

typedef struct {
    uint32_t code;
    unsigned modifiers;
} EditorKey;

EditorKey editor_key_read(void);

#endif
