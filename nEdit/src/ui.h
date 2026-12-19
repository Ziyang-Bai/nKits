#ifndef NEDIT_UI_H
#define NEDIT_UI_H

#include "editor.h"
#include "input.h"
#include "ime.h"
#include "../../common/language.h"

#include <stdbool.h>


typedef struct {
    bool initialized;
    bool full_width;
    size_t left_x;
    const ImeView *composition;
    unsigned modifiers;
} Ui;

bool ui_init(Ui *ui);
void ui_destroy(Ui *ui);
void ui_draw(Ui *ui, Editor *editor, const char *message,
             bool caps_lock, unsigned modifiers);
void ui_message(const char *title, const char *message);
int ui_confirm_save(Ui *ui);
char *ui_prompt(const char *title, const char *label, const char *initial);
char *ui_choose_file(Ui *ui, const char *initial_path, bool *create, bool home);
InputAction ui_show_menu(Ui *ui);
int ui_clipboard_menu(const char *title, const char *const *items, unsigned count, unsigned selected);
uint32_t ui_choose_symbol(Ui *ui);

#endif
