#ifndef NSEE_TEST_LIBNDLS_H
#define NSEE_TEST_LIBNDLS_H

#include <stdbool.h>
#include <stdint.h>

typedef enum { SCR_TYPE_INVALID, SCR_320x240_565 } scr_type_t;
enum {
    KEY_NSPIRE_ESC, KEY_NSPIRE_ENTER, KEY_NSPIRE_RET, KEY_NSPIRE_CLICK,
    KEY_NSPIRE_UP, KEY_NSPIRE_DOWN, KEY_NSPIRE_LEFT, KEY_NSPIRE_RIGHT,
    KEY_NSPIRE_MENU, KEY_NSPIRE_F, KEY_NSPIRE_R, KEY_NSPIRE_LP, KEY_NSPIRE_RP,
    KEY_NSPIRE_0, KEY_NSPIRE_1, KEY_NSPIRE_2, KEY_NSPIRE_3, KEY_NSPIRE_4,
    KEY_NSPIRE_5, KEY_NSPIRE_6, KEY_NSPIRE_7, KEY_NSPIRE_8, KEY_NSPIRE_9,
    KEY_NSPIRE_UPRIGHT, KEY_NSPIRE_LEFTUP, KEY_NSPIRE_RIGHTDOWN, KEY_NSPIRE_DOWNLEFT,
    KEY_NSPIRE_PLUS, KEY_NSPIRE_MINUS, KEY_NSPIRE_MULTIPLY, KEY_NSPIRE_DIVIDE
};
typedef struct {
    unsigned contact, pressed;
    uint8_t x_velocity, y_velocity;
} touchpad_report_t;

int isKeyPressed(int key);
void wait_no_key_pressed(void);
void msleep(unsigned milliseconds);
void lcd_blit(void *pixels, scr_type_t mode);
int lcd_init(scr_type_t mode);
int touchpad_scan(touchpad_report_t *report);
bool nl_isstartup(void);
const char *get_documents_dir(void);
void show_msgbox(const char *title, const char *body);
void cfg_register_fileext(const char *extension, const char *program);
void cfg_open(void);
const char *cfg_get(const char *key);
void cfg_close(void);

#endif
