#include "editor_keys.h"
#include "repeat.h"

#include <libndls.h>
#include <stddef.h>

static const struct {
    const t_key *key;
    uint32_t code;
} keys[] = {
    {&KEY_NSPIRE_LEFT, ED_LEFT}, {&KEY_NSPIRE_RIGHT, ED_RIGHT},
    {&KEY_NSPIRE_UP, ED_UP}, {&KEY_NSPIRE_DOWN, ED_DOWN},
    {&KEY_NSPIRE_DEL, ED_DEL}, {&KEY_NSPIRE_HOME, ED_HOME},
    {&KEY_NSPIRE_MENU, ED_MENU}, {&KEY_NSPIRE_ESC, ED_EXIT},
    {&KEY_NSPIRE_RET, '\n'}, {&KEY_NSPIRE_ENTER, '\n'}, {&KEY_NSPIRE_TAB, '\t'},
    {&KEY_NSPIRE_A, 'a'}, {&KEY_NSPIRE_B, 'b'}, {&KEY_NSPIRE_C, 'c'},
    {&KEY_NSPIRE_D, 'd'}, {&KEY_NSPIRE_E, 'e'}, {&KEY_NSPIRE_F, 'f'},
    {&KEY_NSPIRE_G, 'g'}, {&KEY_NSPIRE_H, 'h'}, {&KEY_NSPIRE_I, 'i'},
    {&KEY_NSPIRE_J, 'j'}, {&KEY_NSPIRE_K, 'k'}, {&KEY_NSPIRE_L, 'l'},
    {&KEY_NSPIRE_M, 'm'}, {&KEY_NSPIRE_N, 'n'}, {&KEY_NSPIRE_O, 'o'},
    {&KEY_NSPIRE_P, 'p'}, {&KEY_NSPIRE_Q, 'q'}, {&KEY_NSPIRE_R, 'r'},
    {&KEY_NSPIRE_S, 's'}, {&KEY_NSPIRE_T, 't'}, {&KEY_NSPIRE_U, 'u'},
    {&KEY_NSPIRE_V, 'v'}, {&KEY_NSPIRE_W, 'w'}, {&KEY_NSPIRE_X, 'x'},
    {&KEY_NSPIRE_Y, 'y'}, {&KEY_NSPIRE_Z, 'z'},
    {&KEY_NSPIRE_0, '0'}, {&KEY_NSPIRE_1, '1'}, {&KEY_NSPIRE_2, '2'},
    {&KEY_NSPIRE_3, '3'}, {&KEY_NSPIRE_4, '4'}, {&KEY_NSPIRE_5, '5'},
    {&KEY_NSPIRE_6, '6'}, {&KEY_NSPIRE_7, '7'}, {&KEY_NSPIRE_8, '8'},
    {&KEY_NSPIRE_9, '9'}, {&KEY_NSPIRE_SPACE, ' '}, {&KEY_NSPIRE_PERIOD, '.'},
    {&KEY_NSPIRE_COMMA, ','}, {&KEY_NSPIRE_PLUS, '+'}, {&KEY_NSPIRE_MINUS, '-'},
    {&KEY_NSPIRE_MULTIPLY, '*'}, {&KEY_NSPIRE_DIVIDE, '/'}, {&KEY_NSPIRE_LP, '('},
    {&KEY_NSPIRE_RP, ')'}, {&KEY_NSPIRE_EQU, '='}, {&KEY_NSPIRE_APOSTROPHE, '\''},
    {&KEY_NSPIRE_COLON, ':'}, {&KEY_NSPIRE_BAR, '|'}, {&KEY_NSPIRE_QUES, '?'},
    {&KEY_NSPIRE_QUOTE, '"'}, {&KEY_NSPIRE_NEGATIVE, ED_NEGATIVE},
    {&KEY_NSPIRE_EXP, '^'}, {&KEY_NSPIRE_SQU, 0xb2}, {&KEY_NSPIRE_FRAC, '/'},
    {&KEY_NSPIRE_EE, 'E'}, {&KEY_NSPIRE_THETA, 0x3b8},
    {&KEY_NSPIRE_TENX, ED_TENX}, {&KEY_NSPIRE_eEXP, ED_EEXP},
    {&KEY_NSPIRE_QUESEXCL, ED_PUNCT}, {&KEY_NSPIRE_PI, ED_PI},
    {&KEY_NSPIRE_FLAG, ED_FLAG}, {&KEY_NSPIRE_CAT, ED_CATALOG},
    {&KEY_NSPIRE_TRIG, ED_TRIG}, {&KEY_NSPIRE_VAR, ED_VAR}
};

/* Track physical keys, so releasing a chord cannot type its last letter again. */
static int scan_key(bool pressed) {
    static bool down[sizeof(keys) / sizeof(keys[0])];
    static int active;
    size_t i;
    int next = 0;
    static bool was_pressed;
    if (!pressed && !was_pressed) return 0;
    was_pressed = pressed;
    for (i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i) {
        bool now = pressed && (isKeyPressed)(keys[i].key);
        if (now && !down[i] && !next) next = (int)i + 1;
        down[i] = now;
    }
    if (next || (active && !down[active - 1])) active = next;
    return active;
}

EditorKey editor_key_read(void) {
    static KeyRepeat repeat;
    static unsigned held, latched, shown, repeated;
    static bool caps, caps_pending;
    unsigned elapsed = 0;
    for (;;) {
        bool pressed = any_key_pressed();
        unsigned mods = 0;
        int key = scan_key(pressed);
        uint32_t code = key ? keys[key - 1].code : 0;
        bool navigation = code == ED_LEFT || code == ED_RIGHT || code == ED_UP || code == ED_DOWN;
        bool first = key != repeat.key;
        if (pressed && (isKeyPressed)(&KEY_NSPIRE_CTRL)) mods |= EDITOR_CTRL;
        if (pressed && (isKeyPressed)(&KEY_NSPIRE_SHIFT)) mods |= EDITOR_SHIFT;
        if (mods & ~held) {
            latched ^= mods & ~held;
            caps_pending = (mods | latched) == (EDITOR_CTRL | EDITOR_SHIFT);
        }
        held = mods;
        if (key_repeat(&repeat, key, navigation || code == ED_DEL, elapsed)) {
            if (first) repeated = latched & ~held;
            mods |= repeated;
            latched = shown = 0;
            caps_pending = false;
            if (mods & EDITOR_CTRL) {
                switch (code) {
                    case ' ': return (EditorKey){'_', 0};
                    case '*': return (EditorKey){'"', 0};
                    case ',': return (EditorKey){',', 0};
                    case 0xb2: return (EditorKey){0x221a, 0};
                }
            } else {
                if (code >= 'a' && code <= 'z' && caps != !!(mods & EDITOR_SHIFT))
                    code -= 'a' - 'A';
                if (code == ED_NEGATIVE) code = '-';
            }
            return (EditorKey){code, mods};
        }
        if (caps_pending && !held) {
            caps_pending = false;
            caps = !caps;
            latched = shown = 0;
            return (EditorKey){ED_CAPS, caps};
        }
        if (!key && shown != (latched | held)) {
            shown = latched | held;
            return (EditorKey){ED_MODIFIERS, shown};
        }
        elapsed = 10;
        msleep(elapsed);
    }
}
