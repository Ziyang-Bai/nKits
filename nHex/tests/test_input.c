#include "common/tests/editor_keys.h"

int main(void) {
    test_keys();
    PLAY(TAP(SPACE), CHORD(800, SHIFT, SPACE), RELEASE, TAP(A));
    expect(INPUT_CHARACTER, ' '); expect(INPUT_CHARACTER, ' '); expect(INPUT_CHARACTER, 'a');
    PLAY(TAP(CTRL), TAP(E), CHORD(490, SHIFT, DOWN), RELEASE, TAP(UP));
    expect(INPUT_MODIFIERS, EDITOR_CTRL);
    expect(INPUT_EXTEND, 0);
    expect(INPUT_PAGE_DOWN, 0); expect(INPUT_PAGE_DOWN, 0); expect(INPUT_PAGE_DOWN, 0);
    expect(INPUT_UP, 0);
    PLAY(HOLD(900, 1), RELEASE, HOLD(900, F), RELEASE, HOLD(900, TAB), RELEASE, TAP(PI), TAP(FLAG));
    expect(INPUT_CHARACTER, '1'); expect(INPUT_CHARACTER, 'f'); expect(INPUT_TOGGLE_MODE, 0);
    expect(INPUT_UNSUPPORTED, 0); expect(INPUT_UNSUPPORTED, 0);
    PLAY(TAP(CAT), TAP(QUESEXCL), CHORD(30, CTRL, EQU), RELEASE,
         CHORD(30, CTRL, LP), RELEASE, CHORD(30, CTRL, RP));
    expect(INPUT_SYMBOLS, SYMBOL_ASCII); expect(INPUT_SYMBOLS, SYMBOL_ASCII_PUNCT);
    expect(INPUT_SYMBOLS, SYMBOL_ASCII_RELATIONS);
    expect(INPUT_CHARACTER, '['); expect(INPUT_CHARACTER, '{');
    PLAY(TAP(DEL), CHORD(30, CTRL, A), RELEASE, CHORD(30, CTRL, C), RELEASE,
         CHORD(30, CTRL, V), RELEASE, CHORD(30, CTRL, X));
    for (int i = 0; i < 5; ++i) expect(INPUT_NONE, 0);
    puts("PASS nHex: native modifiers, navigation and single-byte input");
    return 0;
}
