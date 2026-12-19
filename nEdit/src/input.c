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
        case ED_FLAG: action = INPUT_IME_NEXT; break;
        case ED_MENU: action = INPUT_MENU; break;
        case ED_EXIT: action = INPUT_EXIT; break;
        case ED_HOME: action = shift ? INPUT_SELECT_HOME : INPUT_HOME; break;
        case ED_LEFT:
            action = ctrl ? (shift ? INPUT_SELECT_HOME : INPUT_HOME) :
                            (shift ? INPUT_SELECT_LEFT : INPUT_LEFT);
            break;
        case ED_RIGHT:
            action = ctrl ? (shift ? INPUT_SELECT_END : INPUT_END) :
                            (shift ? INPUT_SELECT_RIGHT : INPUT_RIGHT);
            break;
        case ED_UP:
            action = ctrl ? (shift ? INPUT_SELECT_DOCUMENT_HOME : INPUT_DOCUMENT_HOME) :
                            (shift ? INPUT_SELECT_UP : INPUT_UP);
            break;
        case ED_DOWN:
            action = ctrl ? (shift ? INPUT_SELECT_DOCUMENT_END : INPUT_DOCUMENT_END) :
                            (shift ? INPUT_SELECT_DOWN : INPUT_DOWN);
            break;
        case ED_DEL: action = ctrl ? INPUT_DELETE : INPUT_BACKSPACE; break;
        case ED_PUNCT: return (InputEvent){INPUT_SYMBOLS, SYMBOL_PUNCT};
        case ED_PI: return (InputEvent){INPUT_SYMBOLS, SYMBOL_CONSTANTS};
        case ED_CATALOG: return (InputEvent){INPUT_SYMBOLS, ctrl ? SYMBOL_CATALOG : 0};
        case ED_TRIG: return (InputEvent){INPUT_TEMPLATE, TEMPLATE_TRIG};
        case ED_TENX: return (InputEvent){INPUT_TEMPLATE, ctrl ? TEMPLATE_LOG : TEMPLATE_TEN};
        case ED_EEXP: return (InputEvent){INPUT_TEMPLATE, ctrl ? TEMPLATE_LN : TEMPLATE_EXP};
        case ED_NEGATIVE: return (InputEvent){INPUT_TEMPLATE, TEMPLATE_ANS};
        case ED_VAR: return ctrl ? (InputEvent){INPUT_CHARACTER, 0x2192} : (InputEvent){INPUT_SYMBOLS, 0};
        case '\n': action = INPUT_NEWLINE; break;
        case '\t': action = INPUT_TAB; break;
        case ' ': return shift ? (InputEvent){INPUT_WIDTH, 0} : (InputEvent){INPUT_CHARACTER, ' '};
        default:
            if (!ctrl) return (InputEvent){INPUT_CHARACTER, key.code};
            switch (key.code) {
                case 'a': action = INPUT_SELECT_ALL; break;
                case 'c': action = shift ? INPUT_SEND : INPUT_COPY; break;
                case 'x': action = INPUT_CUT; break;
                case 'v': action = shift ? INPUT_HISTORY : INPUT_PASTE; break;
                case 'g': action = INPUT_GOTO; break;
                case 'n': action = INPUT_NEW; break;
                case 'o': action = INPUT_OPEN; break;
                case 'r': action = INPUT_RELOAD; break;
                case 's': action = shift ? INPUT_SAVE_AS : INPUT_SAVE; break;
                case '9': action = INPUT_PAGE_UP; break;
                case '3': action = INPUT_PAGE_DOWN; break;
                case '(': return (InputEvent){INPUT_PAIR, '['};
                case ')': return (InputEvent){INPUT_PAIR, '{'};
                case '=': return (InputEvent){INPUT_SYMBOLS, SYMBOL_RELATIONS};
                default: action = INPUT_NONE; break;
            }
    }
    return (InputEvent){action, 0};
}
