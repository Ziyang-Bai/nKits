#ifndef NTEXTS_INTERFACE_TEST_LIBNDLS_H
#define NTEXTS_INTERFACE_TEST_LIBNDLS_H

#include <ngc.h>

#ifdef _WIN32
#include <direct.h>
#define mkdir(path, mode) _mkdir(path)
#endif

typedef enum { SCR_320x240_565 = 1 } scr_type_t;
enum {
    KEY_NSPIRE_CTRL, KEY_NSPIRE_UP, KEY_NSPIRE_DOWN, KEY_NSPIRE_LEFT,
    KEY_NSPIRE_RIGHT, KEY_NSPIRE_RET, KEY_NSPIRE_ENTER, KEY_NSPIRE_CLICK,
    KEY_NSPIRE_ESC, KEY_NSPIRE_MENU, KEY_NSPIRE_B, KEY_NSPIRE_F,
    KEY_NSPIRE_G, KEY_NSPIRE_HOME, KEY_NSPIRE_0, KEY_NSPIRE_NEGATIVE,
    KEY_NSPIRE_MINUS, KEY_NSPIRE_H, KEY_NSPIRE_1, KEY_NSPIRE_2,
    KEY_NSPIRE_3, KEY_NSPIRE_4, KEY_NSPIRE_5, KEY_NSPIRE_6,
    KEY_NSPIRE_7, KEY_NSPIRE_8, KEY_NSPIRE_9
};

int any_key_pressed(void);
int isKeyPressed(int key);
void msleep(unsigned milliseconds);
unsigned nl_ndless_rev(void);
unsigned nl_hwsubtype(void);
void gui_gc_begin(Gc gc);
void gui_gc_blit_to_screen(Gc gc);

const char *get_documents_dir(void);
#endif