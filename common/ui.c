#include "ui.h"
#include "repeat.h"
#include "version.h"

#include <stddef.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <libndls.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static UiLanguage language;
static Gc source;

static unsigned interrupt_mask(void) {
    unsigned value;
    __asm__ volatile("mrs %0, cpsr" : "=r"(value));
    return value & 0xc0u;
}

static void restore_interrupts(unsigned mask) {
    unsigned value;
    __asm__ volatile("mrs %0, cpsr" : "=r"(value));
    value = (value & ~0xc0u) | (mask & 0xc0u);
    __asm__ volatile("msr cpsr_c, %0" :: "r"(value) : "memory", "cc");
}

static bool prefix(const uint16_t *text, const uint16_t *start) {
    if (!text) return false;
    while (*start)
        if (*text++ != *start++) return false;
    return true;
}

UiLanguage ui_language_init(void) {
    static const uint16_t french[] = {'F','r','a','n',0xe7,'a','i','s',0};
    static const uint16_t simplified[] = {0x7b80,0x4f53,0x4e2d,0x6587,0};
    static const uint16_t traditional[] = {0x7e41,0x9ad4,0x4e2d,0x6587,0};
    language = UI_ENGLISH;
    if (!nl_hassyscall(get_res_string)) return language;
    /* The active system pack starts with its language name, date and time formats. */
    const uint16_t *name = (const uint16_t *)get_res_string(0x73797374, 0);
    if (prefix(name, french)) language = UI_FRENCH;
    else if (prefix(name, simplified) || prefix(name, traditional)) language = UI_CHINESE;
    return language;
}

UiLanguage ui_language(void) {
    return language;
}

void ui_language_set(UiLanguage selected) {
    language = selected;
}

const char *ui_text_for(UiLanguage selected, const char *english, const char *chinese, const char *french) {
    if (selected == UI_CHINESE) return chinese;
    if (selected == UI_FRENCH) return french;
    return english;
}

const char *ui_text(const char *english, const char *chinese, const char *french) {
    return ui_text_for(language, english, chinese, french);
}

const char *ui_error(const char *english) {
    static const struct {
        const char *key, *en, *zh, *fr;
    } messages[] = {
        {"CX OS 4.5.5.79 / CX II OS 6.4.0.74 / Ndless r2022 required",
         "CX OS 4.5.5.79 or CX II OS 6.4.0.74 required.", "需要 CX OS 4.5.5.79 或 CX II OS 6.4.0.74。",
         "OS requis : CX 4.5.5.79 ou CX II 6.4.0.74."},
        {"Invalid resident image", "Invalid program image.", "程序映像无效。", "Programme invalide."},
        {"OS display timer unsupported", "Display timer unavailable.", "系统显示计时器不可用。", "Minuterie d'affichage indisponible."},
        {"OS one-second timer unsupported", "Clock timer unavailable.", "系统时钟计时器不可用。", "Minuterie système indisponible."},
        {"Display hook conflict; restart calculator", "Display conflict. Restart the calculator.", "显示钩子冲突，请重启计算器。", "Conflit d'affichage. Redémarrez."},
        {"Restart calculator to update nKits", "Restart to update nKits.", "请重启以更新 nKits。", "Redémarrez pour mettre à jour nKits."},
        {"One-second hook conflict; restart calculator", "Timer conflict. Restart the calculator.", "计时器钩子冲突，请重启计算器。", "Conflit de minuterie. Redémarrez."},
        {"OS time callback unsupported", "System clock unavailable.", "系统时钟回调不可用。", "Horloge système indisponible."},
        {"OS framebuffer unsupported", "System display unavailable.", "系统显示缓冲区不可用。", "Affichage système indisponible."},
        {"Native callback ABI unsupported", "System callbacks unavailable.", "系统回调接口不可用。", "Rappels système indisponibles."},
        {"Event hook conflict; restart calculator", "Input conflict. Restart the calculator.", "输入钩子冲突，请重启计算器。", "Conflit d'entrée. Redémarrez."},
        {"Native event queue unsupported", "System input queue unavailable.", "系统输入队列不可用。", "File d'événements indisponible."},
        {"Native event activity ABI unsupported", "System input interface unavailable.", "系统输入接口不可用。", "Interface d'entrée indisponible."},
        {"Resident display allocation failed", "Not enough display memory.", "显示内存不足。", "Mémoire d'affichage insuffisante."},
        {"Resident hook changed during installation", "Installation conflict. Restart the calculator.", "安装时发生冲突，请重启计算器。", "Conflit d'installation. Redémarrez."},
        {"Restart calculator to update this program", "Restart to update this program.", "请重启以更新程序。", "Redémarrez pour mettre à jour ce programme."},
        {"Resident slots full", "Too many resident programs. Restart the calculator.", "驻留程序过多，请重启计算器。", "Trop de programmes résidents. Redémarrez."},
        {"Resident program is not installed", "Program is not loaded.", "程序尚未加载。", "Programme non chargé."},
        {"Native explorer unsupported; no explorer changes made", "Document browser unavailable.", "系统文档浏览器不可用。", "Navigateur de documents indisponible."},
        {"Explorer hook changed; no explorer changes made", "Browser conflict. Restart the calculator.", "浏览器钩子冲突，请重启计算器。", "Conflit du navigateur. Redémarrez."}
    };
    if (!english) return ui_text("Operation failed.", "操作失败。", "Échec de l'opération.");
    for (unsigned i = 0; i < sizeof(messages) / sizeof(messages[0]); ++i)
        if (!strcmp(english, messages[i].key))
            return ui_text(messages[i].en, messages[i].zh, messages[i].fr);
    return english;
}

Gc ui_gc_copy(Gc source) {
    UiGcSetPort set_port = source ? ui_gc_port_setter(source) : NULL;
    if (!set_port) return NULL;
    UiGcState state = ui_gc_save(source);
    gui_gc_begin(source);
    void *port = source[10];
    Gc gc = gui_gc_copy(source, 320, 240);
    if (gc) gui_gc_setRegion(gc, 0, 0, 320, 240, 0, 0, 320, 240);
    gui_gc_finish(source);
    ui_gc_restore(source, &state);
    set_port(port);
    return gc;
}

bool ui_pause_refresh(UiRefresh *refresh) {
    uint32_t marker = *(volatile uint32_t *)0x10000020u;
    if (marker != 0x1042aee0u && marker != 0x10429ec0u) return true;

    /* OS 6.4's display driver: context literal and TMS_Control_Timer call.
       Resolve relocated data/code through the HAL shared by CAS and non-CAS. */
    if (*(const uint32_t *)0x10006c94u != 0xe59f406cu) return false;
    uint32_t slot = *(const uint32_t *)0x10006d08u;
    uint32_t call = *(const uint32_t *)0x10006e90u;
    if (slot < 0x10000000u || slot > 0x13fffffcu || (slot & 3) ||
        (call & 0xff000000u) != 0xeb000000u) return false;
    uint32_t context = *(const uint32_t *)(uintptr_t)slot;
    if (context < 0x10000000u || context > 0x13ffff7cu || (context & 3))
        return false;
    uint8_t *timer = (uint8_t *)(uintptr_t)context + 0x10;
    if (*(const uint32_t *)(timer + 0x0c) != 0x54494d45u ||
        memcmp(timer + 0x10, "DISPCPY", 8)) return false;
    uintptr_t control = 0x10006e98u + ((int32_t)(call << 8) >> 6);
    if (control < 0x10000000u || control >= 0x14000000u) return false;
    if (*(volatile uint8_t *)(timer + 0x20)) {
        refresh->control = (int (*)(void *, unsigned))control;
        if (refresh->control(timer, 4)) return false;
        refresh->timer = timer;
    }
    return true;
}

void ui_resume_refresh(UiRefresh *refresh) {
    if (refresh->timer) {
        refresh->control(refresh->timer, 5);
        refresh->timer = NULL;
    }
}

bool ui_canvas_open(UiCanvas *canvas) {
    unsigned mask = interrupt_mask();
    if (!source) source = gui_gc_global_GC();
    canvas->gc = ui_gc_copy(source);
    if (!canvas->gc) { restore_interrupts(mask); return false; }
    restore_interrupts(mask);
    ui_canvas_begin(canvas);
    gui_gc_setColorRGB(canvas->gc, 255, 255, 255);
    gui_gc_fillRect(canvas->gc, 0, 0, 320, 240);
    ui_canvas_end(canvas);
    restore_interrupts(mask);
    return true;
}

void ui_canvas_close(UiCanvas *canvas) {
    unsigned mask = interrupt_mask();
    if (canvas->gc) gui_gc_free(canvas->gc);
    canvas->gc = NULL;
    restore_interrupts(mask);
}

void ui_canvas_begin(UiCanvas *canvas) {
    canvas->interrupt_mask = interrupt_mask();
    gui_gc_begin(canvas->gc);
    gui_gc_setFont(canvas->gc, Regular10);
    gui_gc_clipRect(canvas->gc, 0, 0, 320, 240, GC_CRO_SET);
}

void ui_gc_finish(Gc gc) {
    gui_gc_finish(gc);
    ui_gc_restore_port(gc);
}

void ui_canvas_end(UiCanvas *canvas) {
    ui_gc_finish(canvas->gc);
    restore_interrupts(canvas->interrupt_mask);
}

uint16_t *ui_canvas_pixels(const UiCanvas *canvas) {
    void **surface = *(void ***)canvas->gc[9];
    return *(uint16_t **)surface[8];
}

void ui_canvas_text(UiCanvas *canvas, int x, int y, int width, const char *text, int rgb) {
    gui_gc_clipRect(canvas->gc, x, 0, width, 240, GC_CRO_SET);
    ui_draw_text(canvas->gc, text, x, y - 4, Regular10, rgb);
    gui_gc_clipRect(canvas->gc, 0, 0, 320, 240, GC_CRO_SET);
}

enum { BACK = 1, ACCEPT, UP, DOWN, LEFT, RIGHT, SAVE, DIGIT = 10 };
enum { NAV_VERTICAL = 1, NAV_HORIZONTAL = 2, NAV_HELP = 4 };

static int pressed(bool menu_back) {
    static const t_key *const digits[] = {
        &KEY_NSPIRE_1, &KEY_NSPIRE_2, &KEY_NSPIRE_3,
        &KEY_NSPIRE_4, &KEY_NSPIRE_5, &KEY_NSPIRE_6,
        &KEY_NSPIRE_7, &KEY_NSPIRE_8, &KEY_NSPIRE_9
    };
    if (isKeyPressed(KEY_NSPIRE_ESC)) return BACK;
    if (menu_back && isKeyPressed(KEY_NSPIRE_MENU)) return BACK;
    if (isKeyPressed(KEY_NSPIRE_ENTER) || isKeyPressed(KEY_NSPIRE_RET) ||
        isKeyPressed(KEY_NSPIRE_CLICK)) return ACCEPT;
    if (isKeyPressed(KEY_NSPIRE_UP)) return UP;
    if (isKeyPressed(KEY_NSPIRE_DOWN)) return DOWN;
    if (isKeyPressed(KEY_NSPIRE_LEFT)) return LEFT;
    if (isKeyPressed(KEY_NSPIRE_RIGHT)) return RIGHT;
    if (isKeyPressed(KEY_NSPIRE_TAB)) return SAVE;
    for (unsigned i = 0; i < sizeof(digits) / sizeof(*digits); ++i)
        if (isKeyPressed(*digits[i])) return DIGIT + (int)i;
    return 0;
}

static int input(KeyRepeat *repeat, unsigned navigation) {
    for (unsigned elapsed = 0; ; elapsed = 20) {
        int key = pressed(navigation & NAV_HELP);
        bool repeatable = ((navigation & NAV_VERTICAL) && (key == UP || key == DOWN)) ||
                          ((navigation & NAV_HORIZONTAL) && (key == LEFT || key == RIGHT)) ||
                          ((navigation & NAV_HELP) && key == SAVE);
        if (key_repeat(repeat, key, repeatable, elapsed)) return key;
        msleep(20);
    }
}

static void present(UiCanvas *canvas) {
    ui_canvas_end(canvas);
    lcd_blit(ui_canvas_pixels(canvas), SCR_320x240_565);
}

int ui_menu(UiCanvas *canvas, const char *heading, const char *const *items,
            unsigned count, unsigned selected) {
    if (!count) return -1;
    unsigned mask = interrupt_mask();
    /* SDK polling acknowledges its timer with CPU IRQs masked. */
    restore_interrupts(mask | 0x80u);
    int result = -1;
    if (selected >= count) selected = count - 1;
    unsigned first = selected >= UI_VISIBLE_ROWS ? selected - UI_VISIBLE_ROWS + 1 : 0;
    KeyRepeat repeat = {0};
    wait_no_key_pressed();
    for (;;) {
        ui_canvas_begin(canvas);
        ui_draw_header(canvas->gc, &ui_themes[0], heading);
        for (unsigned i = first; i < count && i < first + UI_VISIBLE_ROWS; ++i)
            ui_draw_row(canvas->gc, &ui_themes[0], UI_LIST_Y + (int)(i - first) * UI_ROW_HEIGHT,
                        items[i], i == selected);
        ui_draw_footer(canvas->gc, &ui_themes[0],
            ui_text("1-9 / Arrows: select  Enter: open  Esc: back",
                    "1-9 / 方向键选择  Enter 打开  Esc 返回",
                    "1-9 / Flèches : choisir  Entrée : ouvrir  Échap : retour"));
        present(canvas);
        int key = input(&repeat, NAV_VERTICAL | NAV_HORIZONTAL);
        if (key == BACK) break;
        if (key == ACCEPT) { result = (int)selected; break; }
        if (key >= DIGIT && (unsigned)(key - DIGIT) < count) { result = key - DIGIT; break; }
        if (key == UP || key == LEFT) selected = selected ? selected - 1 : count - 1;
        if (key == DOWN || key == RIGHT) selected = (selected + 1) % count;
        if (selected < first) first = selected;
        if (selected >= first + UI_VISIBLE_ROWS) first = selected - UI_VISIBLE_ROWS + 1;
    }
    wait_no_key_pressed();
    restore_interrupts(mask);
    return result;
}

void ui_message(const char *title, const char *body) {
    unsigned mask = interrupt_mask(), top = 0;
    KeyRepeat repeat = {0};
    UiCanvas canvas;
    restore_interrupts(mask | 0x80u);
    wait_no_key_pressed();
    if (!ui_canvas_open(&canvas)) {
        restore_interrupts(0);
        show_msgbox(title, body);
        restore_interrupts(mask);
        return;
    }
    for (;;) {
        ui_canvas_begin(&canvas);
        ui_draw_header(canvas.gc, &ui_themes[0], title);
        int height = UI_FOOTER_Y - UI_LIST_Y - 6;
        int rows = ui_draw_paragraph(canvas.gc, body, 10, UI_LIST_Y, UI_WIDTH - 20,
                                     height, Regular10, ui_themes[0].fg, top);
        unsigned visible = (unsigned)(height / ui_line_height(canvas.gc, Regular10));
        ui_draw_footer(canvas.gc, &ui_themes[0],
            ui_text("Up/Down: scroll  Enter/Esc: back", "上下滚动  Enter/Esc 返回",
                    "Haut/Bas : défiler  Entrée/Échap : retour"));
        present(&canvas);
        int key = input(&repeat, NAV_VERTICAL | NAV_HORIZONTAL);
        if (key == ACCEPT || key == BACK) break;
        if ((key == UP || key == LEFT) && top) --top;
        if ((key == DOWN || key == RIGHT) && top + visible < (unsigned)rows) ++top;
    }
    wait_no_key_pressed();
    ui_canvas_close(&canvas);
    restore_interrupts(mask);
}

int ui_confirm(const char *title, const char *body, const char *first, const char *second) {
    unsigned mask = interrupt_mask(), selected = 1, top = 0;
    UiCanvas canvas;
    restore_interrupts(mask | 0x80u);
    wait_no_key_pressed();
    if (!ui_canvas_open(&canvas)) {
        restore_interrupts(0);
        int result = show_msgbox_2b(title, body, first, second);
        restore_interrupts(mask);
        return result == 1 ? 1 : 2;
    }
    int result = 2;
    KeyRepeat repeat = {0};
    for (;;) {
        ui_canvas_begin(&canvas);
        ui_draw_header(canvas.gc, &ui_themes[0], title);
        int height = 154 - UI_LIST_Y;
        int rows = ui_draw_paragraph(canvas.gc, body, 10, UI_LIST_Y, UI_WIDTH - 20,
                                     height, Regular10, ui_themes[0].fg, top);
        unsigned visible = (unsigned)(height / ui_line_height(canvas.gc, Regular10));
        ui_draw_row(canvas.gc, &ui_themes[0], 162, first, selected == 0);
        ui_draw_row(canvas.gc, &ui_themes[0], 162 + UI_ROW_HEIGHT, second, selected == 1);
        ui_draw_footer(canvas.gc, &ui_themes[0],
            rows <= (int)visible ?
                ui_text("Arrows choose  Enter confirm  Esc cancel",
                        "方向键选择 Enter确认 Esc取消",
                        "Flèches choisir Entrée confirmer Esc annuler") :
                ui_text("↑↓ scroll  ←→ choose  Enter confirm  Esc cancel",
                        "↑↓滚动 ←→选择 Enter确认 Esc取消",
                        "↑↓ défiler ←→ choisir Entrée confirmer Esc annuler"));
        present(&canvas);
        int key = input(&repeat, rows > (int)visible ? NAV_VERTICAL : 0);
        if (key == BACK) break;
        if (key == ACCEPT) { result = (int)selected + 1; break; }
        if (key == LEFT || key == RIGHT ||
            (rows <= (int)visible && (key == UP || key == DOWN))) selected ^= 1;
        if (rows > (int)visible && key == UP && top) --top;
        if (rows > (int)visible && key == DOWN && top + visible < (unsigned)rows) ++top;
    }
    ui_canvas_close(&canvas);
    restore_interrupts(mask);
    return result;
}

bool ui_input_u16(const char *title, const char *label, const uint16_t *initial,
                   uint16_t *output, size_t capacity) {
    if (!capacity) return false;
    static const uint16_t empty[] = {0};
    uint16_t heading[UI_LINE_UNITS], prompt[UI_LINE_UNITS];
    unsigned mask = interrupt_mask();
    restore_interrupts(mask | 0x80u);
    String value = string_new(), message = string_new(), caption = string_new();
    bool accepted = false;
    if (value && message && caption) {
        ui_utf8_to_u16(title, heading, UI_LINE_UNITS);
        ui_utf8_to_u16(label, prompt, UI_LINE_UNITS);
        string_set_utf16(value, (const char *)(initial ? initial : empty));
        string_set_utf16(message, (const char *)prompt);
        string_set_utf16(caption, (const char *)heading);
        String fields[] = {message, value};
        wait_no_key_pressed();
        restore_interrupts(0);
        int result = _show_msgUserInput(0, fields, caption->str, message->str);
        restore_interrupts(mask | 0x80u);
        if (result && value->str) {
            const uint16_t *text = (const uint16_t *)value->str;
            size_t length = 0;
            while (length < capacity && text[length]) ++length;
            if (length < capacity) {
                memcpy(output, text, (length + 1) * sizeof(*output));
                accepted = true;
            }
        }
    }
    if (caption) string_free(caption);
    if (message) string_free(message);
    if (value) string_free(value);
    restore_interrupts(mask | 0x80u);
    wait_no_key_pressed();
    restore_interrupts(mask);
    return accepted;
}

bool ui_input_text(const char *title, const char *label, const char *initial,
                    char *output, size_t capacity) {
    if (!capacity || capacity > INT_MAX) return false;
    size_t units = strlen(initial ? initial : "");
    if (units >= INT_MAX) return false;
    ++units;
    if (units < capacity) units = capacity;
    if (units > SIZE_MAX / sizeof(uint16_t)) return false;
    uint16_t local[UI_LINE_UNITS];
    uint16_t *text = units <= UI_LINE_UNITS ? local : malloc(units * sizeof(*text));
    if (!text) return false;
    ui_utf8_to_u16(initial ? initial : "", text, (int)units);
    if (!ui_input_u16(title, label, text, text, units)) {
        if (text != local) free(text);
        return false;
    }
    size_t bytes = 0;
    for (unsigned pass = 0; pass < 2; ++pass) {
        size_t pos = 0;
        for (size_t i = 0; text[i]; ++i) {
            uint32_t value = text[i];
            if (value >= 0xd800 && value <= 0xdbff && text[i + 1] >= 0xdc00 && text[i + 1] <= 0xdfff) {
                value = 0x10000 + ((value - 0xd800) << 10) + text[++i] - 0xdc00;
            } else if (value >= 0xd800 && value <= 0xdfff) value = 0xfffd;
            unsigned count = value < 0x80 ? 1 : value < 0x800 ? 2 : value < 0x10000 ? 3 : 4;
            if (!pass && count >= capacity - pos) {
                if (text != local) free(text);
                return false;
            }
            if (pass) {
                if (count == 1) output[pos] = (char)value;
                else {
                    static const unsigned char lead[] = {0, 0, 0xc0, 0xe0, 0xf0};
                    for (unsigned j = count - 1; j; --j) {
                        output[pos + j] = (char)(0x80 | (value & 63));
                        value >>= 6;
                    }
                    output[pos] = (char)(lead[count] | value);
                }
            }
            pos += count;
        }
        if (!pass) bytes = pos;
    }
    output[bytes] = 0;
    if (text != local) free(text);
    return true;
}

static void field_step(UiField *field, int direction) {
    if (field->type == UI_FIELD_CHECK) *field->value = !*field->value;
    else if (field->type == UI_FIELD_NUMBER) {
        int64_t value = (int64_t)*field->value + (int64_t)direction * field->step;
        if (value < field->min) value = field->min;
        if (value > field->max) value = field->max;
        *field->value = (int)value;
    } else if (field->type == UI_FIELD_CHOICE) {
        int count = 0;
        while (field->choices[count]) ++count;
        if (count) *field->value = (*field->value + direction + count) % count;
    }
}

static void field_edit(const char *title, UiField *field, UiCanvas *canvas) {
    if (field->type == UI_FIELD_TEXT)
        ui_input_text(title, field->label, field->text, field->text, field->capacity);
    else if (field->type == UI_FIELD_LABEL) ui_message(title, field->label);
    else if (field->type == UI_FIELD_CHECK) field_step(field, 1);
    else if (field->type == UI_FIELD_CHOICE) {
        unsigned count = 0;
        while (field->choices[count]) ++count;
        int choice = ui_menu(canvas, field->label, field->choices, count, (unsigned)*field->value);
        if (choice >= 0) *field->value = choice;
    } else {
        char text[32], error[96];
        snprintf(text, sizeof(text), "%d", *field->value);
        if (!ui_input_text(title, field->label, text, text, sizeof(text))) return;
        char *end;
        errno = 0;
        long value = strtol(text, &end, 10);
        bool parsed = text != end;
        while (isspace((unsigned char)*end)) ++end;
        if (parsed && !*end && errno != ERANGE && value >= field->min && value <= field->max)
            *field->value = (int)value;
        else {
            snprintf(error, sizeof(error), ui_text("Enter a value from %d to %d.",
                "请输入 %d 至 %d 之间的数值。", "Saisissez une valeur entre %d et %d."),
                field->min, field->max);
            ui_message(title, error);
        }
    }
}

static unsigned field_rows(const UiField *field) {
    return field && field->type != UI_FIELD_CHECK && field->type != UI_FIELD_LABEL ? 2 : 1;
}

bool ui_form(const char *title, UiField *fields, unsigned count) {
    UiCanvas canvas;
    unsigned mask = interrupt_mask(), selected = 0, first = 0;
    KeyRepeat repeat = {0};
    bool saved = false;
    restore_interrupts(mask | 0x80u);
    if (!ui_canvas_open(&canvas)) { restore_interrupts(mask); return false; }
    wait_no_key_pressed();
    for (;;) {
        ui_canvas_begin(&canvas);
        ui_draw_header(canvas.gc, &ui_themes[0], title);
        for (unsigned i = first, row = 0; i <= count; ++i) {
            unsigned rows = field_rows(i < count ? &fields[i] : NULL);
            if (row + rows > UI_VISIBLE_ROWS) break;
            int y = UI_LIST_Y + (int)row * UI_ROW_HEIGHT;
            row += rows;
            if (i == count) {
                ui_draw_row(canvas.gc, &ui_themes[0], y, ui_text("Save", "保存", "Enregistrer"), i == selected);
                continue;
            }
            UiField *field = &fields[i];
            char value[32];
            const char *text = value;
            if (field->type == UI_FIELD_LABEL) {
                ui_draw_row(canvas.gc, &ui_themes[0], y, field->label, i == selected);
                continue;
            }
            if (field->type == UI_FIELD_CHECK) {
                ui_draw_checkbox(canvas.gc, &ui_themes[0], y, field->label, *field->value != 0, i == selected);
                continue;
            }
            if (field->type == UI_FIELD_NUMBER) snprintf(value, sizeof(value), "%d", *field->value);
            else if (field->type == UI_FIELD_TEXT) text = field->text;
            else text = field->choices[*field->value];
            ui_draw_field_row(canvas.gc, &ui_themes[0], y, field->label, text, i == selected);
        }
        ui_draw_footer(canvas.gc, &ui_themes[0],
            ui_text("Arrows select/change Enter edit Tab save Esc back",
                    "方向键选/改 Enter编辑 Tab保存 Esc返回",
                    "Flèches choix/modif. Entrée éditer Tab sauver Esc retour"));
        present(&canvas);
        unsigned navigation = NAV_VERTICAL;
        if (selected < count && fields[selected].type == UI_FIELD_NUMBER) navigation |= NAV_HORIZONTAL;
        int key = input(&repeat, navigation);
        if (key == BACK) break;
        if (key == SAVE || (key == ACCEPT && selected == count)) { saved = true; break; }
        if (key == UP) selected = selected ? selected - 1 : count;
        else if (key == DOWN) selected = selected == count ? 0 : selected + 1;
        else if (selected < count) {
            if (key == LEFT || key == RIGHT) field_step(&fields[selected], key == LEFT ? -1 : 1);
            if (key == ACCEPT) {
                wait_no_key_pressed();
                repeat = (KeyRepeat){0};
                field_edit(title, &fields[selected], &canvas);
            }
        }
        if (selected < first) first = selected;
        unsigned rows = 0;
        for (unsigned i = first; i <= selected; ++i)
            rows += field_rows(i < count ? &fields[i] : NULL);
        while (rows > UI_VISIBLE_ROWS) {
            rows -= field_rows(first < count ? &fields[first] : NULL);
            ++first;
        }
    }
    wait_no_key_pressed();
    ui_canvas_close(&canvas);
    restore_interrupts(mask);
    return saved;
}

void ui_information_page(UiInformationPage *out, UiLanguage selected,
                         const char *program, const char *description,
                         const char *const help[][3], unsigned count,
                         const char *license, unsigned page) {
    unsigned help_pages = count / UI_INFORMATION_ROWS + (count % UI_INFORMATION_ROWS != 0);
    memset(out, 0, sizeof(*out));
    out->pages = ui_information_pages(count);
    out->page = page % out->pages;
    bool about = out->page >= help_pages;
    out->section = ui_text_for(selected, about ? "About" : "Help",
                              about ? "关于" : "帮助", about ? "À propos" : "Aide");
    out->footer = ui_text_for(selected, "Left/Right pages  Enter/Esc back",
                             "左右 翻页　Enter/Esc 返回",
                             "Gauche/Droite : pages  Entrée/Échap : retour");
    unsigned start = (about ? out->page - help_pages : out->page) * UI_INFORMATION_ROWS;
    unsigned rows = about ? UI_INFORMATION_ABOUT_ROWS : count;
    out->count = rows - start < UI_INFORMATION_ROWS ? rows - start : UI_INFORMATION_ROWS;
    if (about) {
        const char *const lines[UI_INFORMATION_ABOUT_ROWS] = {
            program, description, "",
            "TI-Nspire CX / CX II",
            ui_text_for(selected, "Built for Ndless", "基于 Ndless", "Conçu pour Ndless"),
            ui_text_for(selected, "Version " NKITS_VERSION, "版本 " NKITS_VERSION,
                        "Version " NKITS_VERSION),
            !strcmp(NKITS_STAGE, "Alpha Testing") ?
                ui_text_for(selected, "Alpha testing", "Alpha 测试", "Test alpha") : NKITS_STAGE,
            ui_text_for(selected, "Commit " NKITS_COMMIT, "提交 " NKITS_COMMIT,
                        "Commit " NKITS_COMMIT),
            "",
            ui_text_for(selected, "Copyright (c) 2026 Ziyang-Bai.",
                        "版权所有 (c) 2026 Ziyang-Bai.", "Copyright (c) 2026 Ziyang-Bai."),
            license,
            ui_text_for(selected, "No warranty; see LICENSE.", "不提供担保；详见 LICENSE。",
                        "Aucune garantie ; voir LICENSE.")
        };
        for (unsigned i = 0; i < out->count; ++i) out->lines[i] = lines[start + i];
    } else {
        for (unsigned i = 0; i < out->count; ++i) {
            const char *const *line = help[start + i];
            out->lines[i] = ui_text_for(selected, line[0], line[1], line[2]);
        }
    }
}

void ui_information_draw(Gc gc, UiLanguage selected, const char *program,
                         const char *description, const char *const help[][3],
                         unsigned count, const char *license, unsigned page) {
    UiInformationPage info;
    char title[96];
    ui_information_page(&info, selected, program, description, help, count, license, page);
    snprintf(title, sizeof(title), "%s - %s  %u/%u",
             program, info.section, info.page + 1, info.pages);
    const UiTheme *theme = &ui_themes[0];
    ui_draw_header(gc, theme, title);
    unsigned help_pages = count / UI_INFORMATION_ROWS + (count % UI_INFORMATION_ROWS != 0);
    bool table = info.page < help_pages && info.count && strchr(info.lines[0], '\t');
    for (unsigned i = 0; i < info.count; ++i) {
        if (table)
            ui_draw_table_row(gc, theme, UI_LIST_Y + (int)i * UI_TABLE_ROW_HEIGHT, info.lines[i]);
        else
            ui_draw_row_text(gc, info.lines[i], 10, UI_LIST_Y + (int)i * UI_ROW_HEIGHT,
                             UI_WIDTH - 20, Regular9, theme->fg);
    }
    ui_draw_footer(gc, theme, info.footer);
}

void ui_information(const char *program, const char *description,
                    const char *const help[][3], unsigned count,
                    const char *license, bool about) {
    unsigned mask = interrupt_mask();
    UiCanvas canvas;
    restore_interrupts(mask | 0x80u);
    wait_no_key_pressed();
    if (!ui_canvas_open(&canvas)) {
        restore_interrupts(0);
        show_msgbox(program, ui_text("Cannot open information page.", "无法打开信息页面。",
                                    "Impossible d’ouvrir la page d’information."));
        restore_interrupts(mask);
        return;
    }
    unsigned help_pages = count / UI_INFORMATION_ROWS + (count % UI_INFORMATION_ROWS != 0);
    unsigned page = about ? help_pages : 0, pages = ui_information_pages(count);
    KeyRepeat repeat = {0};
    for (;;) {
        ui_canvas_begin(&canvas);
        ui_information_draw(canvas.gc, language, program, description, help, count, license, page);
        present(&canvas);
        int key = input(&repeat, NAV_HORIZONTAL | NAV_HELP);
        if (key == ACCEPT || key == BACK) break;
        if (key == LEFT) page = (page + pages - 1) % pages;
        if (key == RIGHT || key == SAVE) page = (page + 1) % pages;
    }
    wait_no_key_pressed();
    ui_canvas_close(&canvas);
    restore_interrupts(mask);
}
