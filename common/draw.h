#ifndef NKITS_DRAW_H
#define NKITS_DRAW_H

#include <ngc.h>
#include <stdbool.h>
#include <stdint.h>

#define UI_WIDTH 320
#define UI_HEIGHT 240
#define UI_LINE_UNITS 192
#define UI_FOOTER_Y 216
#define UI_LIST_Y 30
#define UI_ROW_HEIGHT 21
#define UI_TABLE_ROW_HEIGHT 20
#define UI_VISIBLE_ROWS 9
#define UI_EDITOR_Y 28
#define UI_EDITOR_STATUS_Y 196
#define UI_FOLDER_WIDTH 12
#define UI_FOLDER_HEIGHT 8

typedef struct {
    int bg, fg, muted, accent, highlight_bg, highlight_fg;
} UiTheme;

extern const UiTheme ui_themes[3];
/* Row masks, bit UI_FOLDER_WIDTH - 1 at the left edge. */
extern const uint16_t ui_folder_bitmap[UI_FOLDER_HEIGHT];

int ui_utf8_to_u16(const char *text, uint16_t *out, int capacity);
int ui_line_height(Gc gc, gui_gc_Font font);
void ui_draw_text(Gc gc, const char *text, int x, int y, gui_gc_Font font, int color);
void ui_draw_text_clipped(Gc gc, const char *text, int x, int y, int width, gui_gc_Font font, int color);
void ui_draw_u16(Gc gc, const uint16_t *text, int x, int y, gui_gc_Font font, int color);
int ui_draw_wrapped(Gc gc, const char *text, int x, int y, int width, gui_gc_Font font, int color);
/* Returns the total line count; first_line selects the visible part. */
int ui_draw_paragraph(Gc gc, const char *text, int x, int y, int width, int height,
                      gui_gc_Font font, int color, unsigned first_line);
void ui_fill(Gc gc, int x, int y, int width, int height, int color);
/* Drawing uses an already begun GC; the caller owns presentation and input. */
void ui_draw_header(Gc gc, const UiTheme *theme, const char *title);
void ui_draw_row(Gc gc, const UiTheme *theme, int y, const char *text, bool selected);
void ui_draw_row_u16(Gc gc, const UiTheme *theme, int y, const uint16_t *text, bool selected);
void ui_draw_row_text(Gc gc, const char *text, int x, int y, int width, gui_gc_Font font, int color);
/* A tab separates the two clipped table cells. */
void ui_draw_table_row(Gc gc, const UiTheme *theme, int y, const char *text);
/* Standard rows use a 16x16 silhouette; pixel UIs use the compact bitmap. */
void ui_draw_folder_icon(Gc gc, int x, int y, int color);
void ui_draw_file_row(Gc gc, const UiTheme *theme, int y, const char *name,
                      bool directory, bool selected);
/* Labels and values each occupy a full-width row. */
void ui_draw_field_row(Gc gc, const UiTheme *theme, int y, const char *label,
                       const char *value, bool selected);
void ui_draw_checkbox(Gc gc, const UiTheme *theme, int y, const char *label, bool checked, bool selected);
void ui_draw_footer(Gc gc, const UiTheme *theme, const char *text);
void ui_draw_editor_header(Gc gc, const UiTheme *theme, const char *app,
                           const char *file, bool modified, const char *mode);
void ui_draw_editor_status(Gc gc, const UiTheme *theme, const char *position, const char *size);

#endif
