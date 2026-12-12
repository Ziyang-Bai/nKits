#ifndef NKITS_CANVAS_TEST_LIBNDLS_H
#define NKITS_CANVAS_TEST_LIBNDLS_H

#include <stdbool.h>
#include <stdint.h>

typedef struct { int id; } t_key;
#define TEST_KEY(name, value) static const t_key name = {value}
TEST_KEY(KEY_NSPIRE_ESC, 1); TEST_KEY(KEY_NSPIRE_ENTER, 2);
TEST_KEY(KEY_NSPIRE_RET, 3); TEST_KEY(KEY_NSPIRE_CLICK, 4);
TEST_KEY(KEY_NSPIRE_UP, 5); TEST_KEY(KEY_NSPIRE_DOWN, 6);
TEST_KEY(KEY_NSPIRE_LEFT, 7); TEST_KEY(KEY_NSPIRE_RIGHT, 8);
TEST_KEY(KEY_NSPIRE_TAB, 9);
TEST_KEY(KEY_NSPIRE_1, 10); TEST_KEY(KEY_NSPIRE_2, 11);
TEST_KEY(KEY_NSPIRE_3, 12); TEST_KEY(KEY_NSPIRE_4, 13);
TEST_KEY(KEY_NSPIRE_5, 14); TEST_KEY(KEY_NSPIRE_6, 15);
TEST_KEY(KEY_NSPIRE_7, 16); TEST_KEY(KEY_NSPIRE_8, 17);
TEST_KEY(KEY_NSPIRE_9, 18);
TEST_KEY(KEY_NSPIRE_MENU, 19);
TEST_KEY(KEY_NSPIRE_R, 20);
#undef TEST_KEY
bool test_key_pressed(t_key key);
#define isKeyPressed(key) test_key_pressed(key)
void msleep(unsigned milliseconds);
void wait_no_key_pressed(void);
#define SCR_320x240_565 0
#define SCR_320x240_4 1
#define SCR_TYPE_INVALID -1
extern bool is_cx2;
int lcd_type(void);
bool lcd_init(int type);
void lcd_blit(void *pixels, int mode);
bool nl_hassyscall(const void *entry);
unsigned nl_ndless_rev(void);
const uint16_t *get_res_string(unsigned table, unsigned index);
void show_msgbox(const char *title, const char *body);
int show_msgbox_2b(const char *title, const char *body, const char *first, const char *second);
typedef struct { char *str; } *String;
String string_new(void);
void string_set_utf16(String string, const char *text);
void string_free(String string);
int _show_msgUserInput(int flags, String *fields, const char *title, const char *message);
struct s_ns_event;
enum {
    e_gui_gc_copy, e_gui_gc_setRegion, e_gui_gc_begin, e_gui_gc_finish,
    e_gui_gc_free, e_gui_gc_setFont, e_gui_gc_setColorRGB, e_gui_gc_fillRect,
    e_gui_gc_drawString, e_gui_gc_clipRect
};

#endif
