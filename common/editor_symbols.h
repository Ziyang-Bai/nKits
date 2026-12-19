#ifndef NKITS_EDITOR_SYMBOLS_H
#define NKITS_EDITOR_SYMBOLS_H

#include <stdint.h>
#include "repeat.h"

enum {
    SYMBOL_PUNCT = 1, SYMBOL_CONSTANTS, SYMBOL_RELATIONS, SYMBOL_CATALOG,
    SYMBOL_ASCII, SYMBOL_ASCII_PUNCT, SYMBOL_ASCII_RELATIONS, SYMBOL_CHINESE_PUNCT
};

uint32_t editor_symbol(unsigned page, bool full_width);

typedef enum { SYMBOL_MOVE, SYMBOL_ACCEPT, SYMBOL_CANCEL } SymbolStep;
SymbolStep editor_symbol_step(KeyRepeat *repeat, unsigned *selected, unsigned count,
                              unsigned columns, unsigned next_page);

/* TI fonts store these glyphs in the private area; files keep standard Unicode. */
static inline uint16_t editor_glyph(uint16_t code) {
    switch (code) {
        case 0x1d07: return 0xf000; /* ᴇ */
        case 0x02b3: return 0xf001; /* ʳ */
        case 0x1d40: return 0xf002; /* ᵀ */
        case 0x0233: return 0xf004; /* ȳ */
        case 0x2148: return 0xf02f; /* ⅈ */
        case 0x212f: return 0xf03f; /* ℯ */
        case 0x1d4d: return 0xf040; /* ᵍ */
        case 0x2099: return 0xf043; /* ₙ */
        default: return code;
    }
}

enum {
    TEMPLATE_TRIG, TEMPLATE_TEN, TEMPLATE_EXP, TEMPLATE_LOG, TEMPLATE_LN, TEMPLATE_ANS
};
const char *editor_template(unsigned id);

#endif
