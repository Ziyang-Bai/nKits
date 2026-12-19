#ifndef NKITS_UI_H
#define NKITS_UI_H

#include "draw.h"
#include "information.h"
#include <ngc.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

typedef struct {
    Gc gc;
    unsigned interrupt_mask;
} UiCanvas;

typedef struct {
    void *timer;
    int (*control)(void *, unsigned);
} UiRefresh;

/* CX II foreground tools that keep OS interrupts enabled during lcd_blit. */
bool ui_pause_refresh(UiRefresh *refresh);
void ui_resume_refresh(UiRefresh *refresh);

typedef struct {
    void *values[6];
    int x, y;
} UiGcState;

typedef void (*UiGcSetPort)(void *);

static inline UiGcSetPort ui_gc_port_setter(Gc gc) {
    static UiGcSetPort set_port;
    if (set_port) return set_port;
    const uintptr_t *ops = ((void **)gc)[0];
    const uint32_t *finish = (const uint32_t *)ops[4];
    for (unsigned i = 0; i < 31; ++i) {
        if ((finish[i] & 0xfff0ffffu) != 0xe5900028u ||
            (finish[i + 1] & 0xff000000u) != 0xeb000000u) continue;
        uintptr_t target = (uintptr_t)(finish + i + 1) + 8 +
                           ((int32_t)(finish[i + 1] << 8) >> 6);
        set_port = (UiGcSetPort)target;
        return set_port;
    }
    return NULL;
}

/* Native finish restores the font last, selecting this GC again. */
static inline bool ui_gc_restore_port(Gc gc) {
    UiGcSetPort set_port = ui_gc_port_setter(gc);
    if (!set_port) return false;
    set_port(((void **)gc)[10]);
    return true;
}

void ui_gc_finish(Gc gc);
/* Foreground clone; the caller preserves its IRQ/FIQ mask. */
Gc ui_gc_copy(Gc source);

/* Native begin/finish keep caller state and image handles in the color GC. */
static inline UiGcState ui_gc_save(Gc gc) {
    void **words = (void **)gc;
    int *context = (int *)words[9];
    UiGcState state = {{words[8], words[10], words[12], words[13], words[16], words[17]},
                       context[5], context[6]};
    return state;
}

static inline void ui_gc_restore(Gc gc, const UiGcState *state) {
    void **words = (void **)gc;
    int *context = (int *)words[9];
    words[8] = state->values[0];
    words[10] = state->values[1];
    words[12] = state->values[2];
    words[13] = state->values[3];
    words[16] = state->values[4];
    words[17] = state->values[5];
    context[5] = state->x;
    context[6] = state->y;
}

typedef enum {
    UI_FIELD_CHECK, UI_FIELD_NUMBER, UI_FIELD_CHOICE, UI_FIELD_TEXT, UI_FIELD_LABEL
} UiFieldType;

typedef struct {
    const char *label;
    UiFieldType type;
    int *value;
    int min, max, step;
    const char *const *choices; /* NULL-terminated for UI_FIELD_CHOICE. */
    char *text;
    size_t capacity;
} UiField;

void ui_message(const char *title, const char *body);
/* Returns 1/2 with the action key still held so callers can inspect a key chord. */
int ui_confirm(const char *title, const char *body, const char *first, const char *second);
bool ui_input_text(const char *title, const char *label, const char *initial,
                    char *output, size_t capacity);
bool ui_input_u16(const char *title, const char *label, const uint16_t *initial,
                   uint16_t *output, size_t capacity);
/* Fields point to caller-owned draft values; Tab or the Save row accepts them. */
bool ui_form(const char *title, UiField *fields, unsigned count);

int ui_menu(UiCanvas *canvas, const char *heading, const char *const *items, unsigned count, unsigned selected);
void ui_information_draw(Gc gc, UiLanguage language, const char *program,
                         const char *description, const char *const help[][3],
                         unsigned count, const char *license, unsigned page);
void ui_information(const char *program, const char *description,
                    const char *const help[][3], unsigned count,
                    const char *license, bool about);

bool ui_canvas_open(UiCanvas *canvas);
void ui_canvas_close(UiCanvas *canvas);
/* begin/end preserve the caller's native port and IRQ/FIQ mask. */
void ui_canvas_begin(UiCanvas *canvas);
void ui_canvas_end(UiCanvas *canvas);
uint16_t *ui_canvas_pixels(const UiCanvas *canvas);
/* Coordinates are pixels; width clips text using the OS font. */
void ui_canvas_text(UiCanvas *canvas, int x, int y, int width, const char *text, int rgb);

#endif
