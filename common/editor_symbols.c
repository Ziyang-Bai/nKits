#include "editor_symbols.h"
#include "input_symbols.h"
#include "ui.h"

#include <libndls.h>
#include <stddef.h>
#include <stdio.h>

static const wchar_t catalog[] =
    L"πℯⅈᴇ∞θ→_▸°ʳᵍ'∠=≠<≤>≥−+-*·×/÷^±ᵀ√∏Σ∂∫!©@#$%&|\":;,.?(){}[]"
    L"xȳ∑μσΓχ²⁻¹³pŷcnΔμΩΑΒΓΔΕΖΗΘΙΚΛΜΝΞΟΠΡΣΤΥΦΧΨΩ"
    L"αβγδεζηθικλμνξοπρστυφχψω←↑→↓↔↕↦↵⇐⇒⇔⇥⇧¬⊿▪▫▲△▴▶▼▾◀◂◆⊙★✓∥"
    L"$¢£€¥¤∀∃∄∅∆∇∈∉∊∋∌∍∎∂∓∘·∝∟∠∡∣∤∥∦∧∨∩∪∴∵∼≃≈≟≡≢⊂⊆⊙⊥¼½¾¿¬ℂℕℙℚℝℤℎ"
    L"0123456789 ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"
    L"ÀÁÂÃÄÅÆÇÈÉÊËÌÍÎÏÐÑÒÓÔÕÖØÙÚÛÜÝÞßàáâãäåæçèéêëìíîïðñòóôõöøùúûüýþÿ"
    L"ĀāĂăĄąĆćĈĉĊċČčĎďĐđĒēĔĕĖėĘęĚěĜĝĞğĠġĢģĤĥĦħĨĩĪīĬĭĮįİıĲĳĴĵĶķĸ"
    L"ĹĺĻļĽľĿŀŁłŃńŅņŇňŉŊŋŌōŎŏŐőŒœŔŕŖŗŘřŚśŜŝŞşŠšŢţŤťŦŧŨũŪūŬŭŮůŰűŲųŴŵŶŷŸŹźŻżŽžſ"
    L"ǍǎǼǽǾǿ⁰¹²³⁴⁵⁶⁷⁸⁹⁺⁻⁽⁾ⁱⁿ₀₁₂₃₄₅₆₇₈₉₊₋₍₎ₙ\\•‣…~`¡¦§¨´®™¯¶¸«»‹›–—‘’“”‚„";

static const struct {
    const wchar_t *text;
    unsigned columns, count;
} pages[] = {
#define PAGE(text, columns) {text, columns, sizeof(text) / sizeof(wchar_t) - 1}
    [SYMBOL_PUNCT] = PAGE(PINYIN_ENGLISH_SYMBOLS, 6),
    [SYMBOL_CHINESE_PUNCT] = PAGE(PINYIN_CHINESE_SYMBOLS, 8),
    [SYMBOL_CONSTANTS] = PAGE(L"πⅈ∞ℯθ°ʳᵍ'", 5),
    [SYMBOL_RELATIONS] = PAGE(L"><≠≥≤|", 3),
    [SYMBOL_CATALOG] = PAGE(catalog, 11),
    [SYMBOL_ASCII] = PAGE(L"!\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~", 8),
    [SYMBOL_ASCII_PUNCT] = PAGE(L"?!$'%\":;_\\", 5),
    [SYMBOL_ASCII_RELATIONS] = PAGE(L"><|", 3)
#undef PAGE
};

static const char *const trig[] = {
    "sin()", "cos()", "tan()", "csc()", "sec()", "cot()",
    "asin()", "acos()", "atan()", "acsc()", "asec()", "acot()"
};

SymbolStep editor_symbol_step(KeyRepeat *repeat, unsigned *selected, unsigned count,
                              unsigned columns, unsigned next_page) {
    enum { NONE, LEFT, RIGHT, UP, DOWN, NEXT } key;
    for (unsigned elapsed = 0;; elapsed = 10) {
        if (isKeyPressed(KEY_NSPIRE_LEFT)) key = LEFT;
        else if (isKeyPressed(KEY_NSPIRE_RIGHT)) key = RIGHT;
        else if (isKeyPressed(KEY_NSPIRE_UP)) key = UP;
        else if (isKeyPressed(KEY_NSPIRE_DOWN)) key = DOWN;
        else if (isKeyPressed(KEY_NSPIRE_TAB)) key = NEXT;
        else if (isKeyPressed(KEY_NSPIRE_ENTER) || isKeyPressed(KEY_NSPIRE_RET) ||
                 isKeyPressed(KEY_NSPIRE_CLICK)) {
            wait_no_key_pressed();
            return SYMBOL_ACCEPT;
        } else if (isKeyPressed(KEY_NSPIRE_ESC) || isKeyPressed(KEY_NSPIRE_MENU)) {
            wait_no_key_pressed();
            return SYMBOL_CANCEL;
        } else key = NONE;
        if (key_repeat(repeat, key, true, elapsed)) break;
        msleep(10);
    }
    if (key == LEFT) *selected = *selected ? *selected - 1 : count - 1;
    if (key == RIGHT) *selected = (*selected + 1) % count;
    if (key == UP && *selected >= columns) *selected -= columns;
    if (key == DOWN && *selected + columns < count) *selected += columns;
    if (key == NEXT) *selected = next_page < count ? next_page : 0;
    return SYMBOL_MOVE;
}

static int choose(unsigned page, bool full_width) {
    const UiTheme *theme = &ui_themes[0];
    UiCanvas canvas;
    KeyRepeat repeat = {0};
    unsigned columns = page ? pages[page].columns : 6;
    unsigned count = page ? pages[page].count : sizeof(trig) / sizeof(trig[0]);
    unsigned selected = 0, top = 0;
    int width = 308 / columns;
    int result = -1;
    if (!ui_canvas_open(&canvas)) return -1;
    wait_no_key_pressed();
    for (;;) {
        char title[64];
        unsigned i;
        SymbolStep step;
        top = selected / (columns * 6) * (columns * 6);
        ui_canvas_begin(&canvas);
        if (page) snprintf(title, sizeof(title), "%s   U+%04X", ui_text("Symbols", "符号", "Symboles"),
                           (unsigned)pinyin_width(pages[page].text[selected], full_width));
        else snprintf(title, sizeof(title), "%s", ui_text("Trigonometry", "三角函数", "Trigonométrie"));
        ui_draw_header(canvas.gc, theme, title);
        for (i = top; i < count && i < top + columns * 6; ++i) {
            int x = 6 + (i % columns) * width;
            int y = 32 + (i - top) / columns * 30;
            int fg = i == selected ? theme->highlight_fg : theme->fg;
            if (i == selected) ui_fill(canvas.gc, x, y, width, 28, theme->highlight_bg);
            if (page) {
                uint16_t text[2] = {editor_glyph(pinyin_width(pages[page].text[i], full_width)), 0};
                ui_draw_u16(canvas.gc, text, x + width / 2 - 6, y + 5, Regular11, fg);
            } else ui_draw_row_text(canvas.gc, trig[i], x + 2, y + 3, width - 3, Regular9, fg);
        }
        ui_draw_footer(canvas.gc, theme, ui_text("Enter insert   Esc cancel   Tab page", "Enter 插入　Esc 取消　Tab 翻页", "Entrée insérer   Esc retour   Tab page"));
        ui_canvas_end(&canvas);
        lcd_blit(ui_canvas_pixels(&canvas), SCR_320x240_565);
        step = editor_symbol_step(&repeat, &selected, count, columns, top + columns * 6);
        if (step == SYMBOL_ACCEPT) result = (int)selected;
        if (step != SYMBOL_MOVE) break;
    }
    ui_canvas_close(&canvas);
    return result;
}

uint32_t editor_symbol(unsigned page, bool full_width) {
    int index = choose(page, full_width);
    return index < 0 ? 0 : pinyin_width(pages[page].text[index], full_width);
}

const char *editor_template(unsigned id) {
    static const char *const templates[] = {NULL, "10^", "e^", "log()", "ln()", "Ans"};
    int index;
    if (id != TEMPLATE_TRIG) return templates[id];
    index = choose(0, false);
    return index < 0 ? NULL : trig[index];
}
