#ifndef NKITS_INPUT_SYMBOLS_H
#define NKITS_INPUT_SYMBOLS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PINYIN_ENGLISH_SYMBOLS L"?!$°'%\":;_\\"
#define PINYIN_CHINESE_SYMBOLS L"，、。；：？！＃＆＠＄￥￡％＊～／＼｜＋－＿＝．“〈【〔《「『…”〉】〕》」』　"

static inline const wchar_t *pinyin_symbols(bool chinese) {
    return chinese ? PINYIN_CHINESE_SYMBOLS : PINYIN_ENGLISH_SYMBOLS;
}

static inline unsigned pinyin_symbol_columns(bool chinese) {
    return chinese ? 8 : 6;
}

static inline unsigned pinyin_symbol_count(bool chinese) {
    return (chinese ? sizeof(PINYIN_CHINESE_SYMBOLS) : sizeof(PINYIN_ENGLISH_SYMBOLS)) /
        sizeof(wchar_t) - 1;
}

/* tinspirezh has full-width punctuation, but skips digits and Latin letters. */
static inline uint16_t full_width_latin(uint16_t cp) {
    unsigned ascii = cp - 0xfee0u;
    return ascii - '0' < 10 || (ascii | 32u) - 'a' < 26 ? ascii : 0;
}

static inline uint32_t pinyin_width(uint32_t cp, bool full) {
    if (!full || cp < ' ' || cp > '~') return cp;
    return cp == ' ' ? 0x3000 : cp + 0xfee0;
}

#endif
