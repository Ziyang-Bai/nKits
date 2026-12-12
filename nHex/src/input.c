#include "input.h"
#include "common/editor_keys.h"
#include "common/editor_symbols.h"

#include <stdbool.h>

InputEvent input_read(void) {
    EditorKey key = editor_key_read();
    bool ctrl = key.modifiers & EDITOR_CTRL;
    bool shift = key.modifiers & EDITOR_SHIFT;
    InputAction action;
    switch (key.code) {
        case ED_MODIFIERS: return (InputEvent){INPUT_MODIFIERS, key.modifiers};
        case ED_CAPS: return (InputEvent){INPUT_CAPS_LOCK, key.modifiers};
        case ED_EXIT: action = INPUT_EXIT; break;
        case ED_MENU: action = INPUT_MENU; break;
        case ED_HOME: action = INPUT_HOME; break;
        case ED_LEFT: action = ctrl ? INPUT_HOME : INPUT_LEFT; break;
        case ED_RIGHT: action = ctrl ? INPUT_END : INPUT_RIGHT; break;
        case ED_UP: action = shift || ctrl ? INPUT_PAGE_UP : INPUT_UP; break;
        case ED_DOWN: action = shift || ctrl ? INPUT_PAGE_DOWN : INPUT_DOWN; break;
        case ED_CATALOG: return (InputEvent){INPUT_SYMBOLS, SYMBOL_ASCII};
        case ED_PUNCT: return (InputEvent){INPUT_SYMBOLS, SYMBOL_ASCII_PUNCT};
        case ED_PI:
        case ED_FLAG: action = INPUT_UNSUPPORTED; break;
        case '\t': action = INPUT_TOGGLE_MODE; break;
        default:
            if (!ctrl) {
                if (key.code >= ' ' && key.code <= 0x10ffff)
                    return (InputEvent){INPUT_CHARACTER, key.code};
                return (InputEvent){INPUT_NONE, 0};
            }
            switch (key.code) {
                case 'e': action = INPUT_EXTEND; break;
                case 'g': action = INPUT_GOTO; break;
                case 'n': action = INPUT_NEW; break;
                case 'o': action = INPUT_OPEN; break;
                case 'r': action = INPUT_RELOAD; break;
                case 's': action = shift ? INPUT_SAVE_AS : INPUT_SAVE; break;
                case '(': return (InputEvent){INPUT_CHARACTER, '['};
                case ')': return (InputEvent){INPUT_CHARACTER, '{'};
                case '=': return (InputEvent){INPUT_SYMBOLS, SYMBOL_ASCII_RELATIONS};
                default: action = INPUT_NONE; break;
            }
    }
    return (InputEvent){action, 0};
}
