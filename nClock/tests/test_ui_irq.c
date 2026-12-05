#include <libndls.h>
#include <stdio.h>
#include <string.h>
#include "ui.h"
#include "../../common/ui.h"

static unsigned irq_mask(void) {
    unsigned cpsr;
    __asm__ volatile("mrs %0, cpsr" : "=r"(cpsr));
    return cpsr & 0xc0u;
}

static void *current_port(Gc gc) {
    const uintptr_t *ops = gc[0];
    const uint32_t *begin = (const uint32_t *)ops[3];
    for (unsigned i = 0; i < 15; ++i) {
        if ((begin[i] & 0xfff0ffffu) != 0xe2800028u ||
            (begin[i + 1] & 0xff000000u) != 0xeb000000u) continue;
        uintptr_t target = (uintptr_t)(begin + i + 1) + 8 +
                           ((int32_t)(begin[i + 1] << 8) >> 6);
        void *port;
        ((void (*)(void **))target)(&port);
        return port;
    }
    return NULL;
}

static bool canvas_ports(Gc source) {
    UiCanvas outer, inner;
    void *port = current_port(source);
    unsigned mask = irq_mask();
    UiGcState state = ui_gc_save(source);
    if (!port || !ui_canvas_open(&outer)) return false;
    UiGcState current = ui_gc_save(source);
    bool passed = current_port(source) == port && irq_mask() == mask &&
                  !memcmp(&state, &current, sizeof(state));
    for (unsigned i = 0; i < 3; ++i) {
        ui_canvas_begin(&outer);
        passed = passed && outer.gc[10] == port && outer.gc[10] != outer.gc[9];
        ui_canvas_end(&outer);
        passed = passed && current_port(source) == port;
    }
    ui_canvas_begin(&outer);
    void *outer_port = current_port(source);
    unsigned nested_mask = irq_mask();
    if (ui_canvas_open(&inner)) {
        passed = passed && current_port(source) == outer_port;
        passed = passed && irq_mask() == nested_mask;
        ui_canvas_begin(&inner);
        passed = passed && inner.gc[10] == outer_port && inner.gc[10] != inner.gc[9];
        uint16_t text[] = {'W', 0x2211, 0};
        gui_gc_getStringWidth(inner.gc, Regular9, (char *)text, 0, 2);
        gui_gc_setColorRGB(inner.gc, 255, 255, 255);
        gui_gc_fillRect(inner.gc, 0, 0, 320, 240);
        ui_canvas_end(&inner);
        passed = passed && current_port(source) == outer_port;
        passed = passed && irq_mask() == nested_mask;
        ui_canvas_close(&inner);
        passed = passed && current_port(source) == outer_port;
    } else passed = false;
    ui_canvas_end(&outer);
    passed = passed && current_port(source) == port;
    ui_canvas_close(&outer);
    current = ui_gc_save(source);
    return passed && current_port(source) == port && irq_mask() == mask &&
           !memcmp(&state, &current, sizeof(state));
}

static bool confirm_case(const char *title, const char *body, int expected, bool cancel) {
    Gc source = gui_gc_global_GC();
    UiGcState context = ui_gc_save(source);
    void *port = current_port(source);
    unsigned before = irq_mask();
    int choice = ui_confirm(title, body, "Change", "Keep");
    bool held = cancel ? isKeyPressed(KEY_NSPIRE_ESC) :
                isKeyPressed(KEY_NSPIRE_ENTER) || isKeyPressed(KEY_NSPIRE_RET) ||
                isKeyPressed(KEY_NSPIRE_CLICK);
    unsigned after = irq_mask();
    UiGcState current = ui_gc_save(source);
    bool passed = choice == expected && held && before == after &&
                  !memcmp(&context, &current, sizeof(context)) &&
                  current_port(source) == port;
    return passed;
}

static bool run_case(int mask, const char *title) {
    const char *items[] = {"Finish test"};
    Clock clock;
    char result[224];
    int original = TCT_Local_Control_Interrupts(mask);
    unsigned before = irq_mask();
    clock_defaults(&clock);
    Gc source = gui_gc_global_GC();
    UiGcState context = ui_gc_save(source);
    void *port = current_port(source);
    bool port_ok = canvas_ports(source);
    bool confirm_ok = confirm_case("Startup: hold Enter", "2026-11-29\n12:34:56", 2, false);
    if (!clock_ui_open(NULL)) {
        TCT_Local_Control_Interrupts(original);
        ui_message("FAIL", "clock_ui_open failed");
        return false;
    }
    unsigned during = irq_mask();
    UiGcState current = ui_gc_save(source);
    bool context_ok = !memcmp(&context, &current, sizeof(context));
    port_ok = port_ok && current_port(source) == port;
    confirm_ok = confirm_case("Short: Up, then hold Enter", "2026-11-29\n12:34:56", 1, false) && confirm_ok;
    confirm_ok = confirm_case("Short: Down, then hold Enter", "2026-11-29\n12:34:56", 1, false) && confirm_ok;
    confirm_ok = confirm_case("Long: Down, then hold Enter",
        "Line 1\nLine 2\nLine 3\nLine 4\nLine 5\nLine 6\nLine 7\nLine 8\nLine 9\nLine 10\nLine 11\nLine 12",
        2, false) && confirm_ok;
    confirm_ok = confirm_case("Cancel: hold Esc", "2026-11-29\n12:34:56", 2, true) && confirm_ok;
    int checked = 0;
    UiField field = {.label = "Toggle this checkbox", .type = UI_FIELD_CHECK, .value = &checked};
    bool saved = ui_form("Shared form: Enter, then Tab", &field, 1);
    bool form_ok = saved && checked && irq_mask() == during;
    current = ui_gc_save(source);
    context_ok = context_ok && !memcmp(&context, &current, sizeof(context));
    port_ok = port_ok && current_port(source) == port;
    bool menu_ok = clock_ui_menu(&clock, title, items, 0, true, 0) == -1;
    const char *choices[] = {"First", "Second", "Last"};
    menu_ok = clock_ui_menu(&clock, "Resume last item: press Enter", choices, 3, false, 2) == 2 && menu_ok;
    menu_ok = clock_ui_menu(&clock, "Invalid selection: press Enter", choices, 3, false, 3) == 0 && menu_ok;
    menu_ok = clock_ui_menu(&clock, "Negative selection: press Enter", choices, 3, false, -1) == 0 && menu_ok;
    int choice = clock_ui_menu(&clock, title, items, 1, true, 0);
    char text[32];
    clock_ui_close();
    port_ok = port_ok && current_port(source) == port;
    bool native_ok = ui_input_text("Native window: press Enter", "Keep 12:34:56",
                                  "12:34:56", text, sizeof(text)) &&
                     !strcmp(text, "12:34:56") && irq_mask() == before;
    unsigned after = irq_mask();
    TCT_Local_Control_Interrupts(original);
    bool passed = context_ok && port_ok && confirm_ok && form_ok && menu_ok && native_ok && choice == -1 && before == after;
    snprintf(result, sizeof(result), "Ndless r%lu\nParent GC %s; native port %s\nShared confirm %s\nShared form %s\nNative input %s\nExit %d; IRQ/FIQ: before %02x, after %02x",
             (unsigned long)nl_ndless_rev(), context_ok ? "PASS" : "FAIL",
             port_ok ? "PASS" : "FAIL", confirm_ok ? "PASS" : "FAIL",
             form_ok ? "PASS" : "FAIL", native_ok ? "PASS" : "FAIL", choice, before, after);
    ui_message(passed ? "PASS: UI context and IRQ restore" : "FAIL: UI context and IRQ restore", result);
    return passed;
}

int main(void) {
    if (!run_case(0, "IRQ-enabled entry: press Esc")) return 1;
    return run_case(-1, "IRQ-masked entry: press Esc") ? 0 : 1;
}
