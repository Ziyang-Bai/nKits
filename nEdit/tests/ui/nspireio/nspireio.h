#ifndef TEST_NSPIREIO_H
#define TEST_NSPIREIO_H

#include <stdbool.h>

#define SCREEN_WIDTH 320
#define SCREEN_HEIGHT 240
#define NIO_CHAR_WIDTH 6
#define NIO_CHAR_HEIGHT 8

enum {
    NIO_COLOR_WHITE, NIO_COLOR_BLACK, NIO_COLOR_BLUE, NIO_COLOR_GRAY,
    NIO_COLOR_LIGHTBLACK, NIO_COLOR_LIGHTRED, NIO_COLOR_LIGHTYELLOW
};

bool nio_scrbuf_init(void);
void nio_scrbuf_clear(void);
void nio_scrbuf_free(void);
void nio_vram_draw(void);
void nio_vram_fill(unsigned x, unsigned y, unsigned width, unsigned height, unsigned color);
void nio_vram_pixel_puts(int x, int y, const char *text, int background, int foreground);

#endif
