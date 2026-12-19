#ifndef NEDIT_PINYIN_SYSTEM_TEST_LIBNDLS_H
#define NEDIT_PINYIN_SYSTEM_TEST_LIBNDLS_H

#include <stdbool.h>
#include <stdint.h>

typedef struct { int id; } t_key;
static const t_key KEY_NSPIRE_CTRL = {1}, KEY_NSPIRE_SHIFT = {2};

struct s_ns_event {
    uint32_t timestamp;
    uint16_t type, ascii;
    uint32_t key, cursor_x, cursor_y, unknown;
    uint16_t modifiers;
    unsigned char click;
};

enum {
    e_gui_gc_begin = 301, e_gui_gc_finish = 302, e_gui_gc_clipRect = 303,
    e_gui_gc_setColorRGB = 304, e_gui_gc_setFont = 307,
    e_gui_gc_drawString = 316, e_gui_gc_fillRect = 320, e_snprintf = 332
};
const char *get_documents_dir(void);

void clear_cache(void);
unsigned hwtype(void);
unsigned int nl_hwsubtype(void);
unsigned int nl_ndless_rev(void);
#define is_cx2 (nl_hwsubtype() == 2)

#endif
