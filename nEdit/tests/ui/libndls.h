#ifndef TEST_UI_LIBNDLS_H
#define TEST_UI_LIBNDLS_H

#include "../libndls.h"

static const t_key KEY_NSPIRE_CLICK = {76};
#define isKeyPressed(key) isKeyPressed(&(key))
#define SCR_320x240_565 0
typedef int scr_type_t;
int show_msgbox_3b(const char *title, const char *body, const char *first, const char *second, const char *third);
void lcd_blit(void *buffer, int mode);

#endif
