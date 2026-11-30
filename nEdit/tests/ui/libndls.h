#ifndef TEST_UI_LIBNDLS_H
#define TEST_UI_LIBNDLS_H

#include "../libndls.h"

static const t_key KEY_NSPIRE_CLICK = {76};
#define isKeyPressed(key) isKeyPressed(&(key))
#define SCR_320x240_565 0
void lcd_blit(void *buffer, int mode);

#endif
