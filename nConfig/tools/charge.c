#include "charge.h"
#include "common/ui.h"
#include <libndls.h>
#include <stdio.h>

#define L(en, zh, fr) ui_text(en, zh, fr)
#define TITLE L("Charge test", "充电诊断", "Test de charge")

/* CHKBATT posts event 14. The OS owns both the pause and the timed restart. */
typedef int (*CheckBattery)(void);

static CheckBattery check_timer(const Platform *os) {
    if (!os || os->log[17] != 0x54494d45 || os->log[18] != 0x424b4843 ||
        os->log[19] != 0x545441) return NULL;
    uintptr_t addr = os->log[20];
    if (addr < 0x10000000 || addr >= 0x11000000 || (addr & 3)) return NULL;
    const uint32_t *code = (const uint32_t *)addr;
    if (code[0] != 0xe59f000c || code[1] != 0xe3a02000 || code[2] != 0xe3a0100e ||
        code[3] != 0xe1a03002 || (code[4] >> 24) != 0xea || code[5] != (uintptr_t)os->usb + 4)
        return NULL;
    return (CheckBattery)addr;
}

static void progress(UiCanvas *canvas, const Test *test, unsigned seconds, unsigned mv, unsigned input) {
    const UiTheme *theme = &ui_themes[0];
    char line[80];
    ui_canvas_begin(canvas);
    ui_fill(canvas->gc, 0, 0, UI_WIDTH, UI_HEIGHT, theme->bg);
    ui_draw_header(canvas->gc, theme, TITLE);
    const char *phase = test->phase == BEFORE ? L("Baseline", "采集初始电压", "Avant le test") :
        test->phase == WAIT_CHECK ? L("Waiting for OS", "等待系统自检", "Attente du système") :
        test->phase == PAUSED ? L("Charge paused by OS", "系统已暂停充电", "Charge suspendue") :
        L("Charge enabled again", "系统已恢复充电使能", "Charge réactivée");
    snprintf(line, sizeof(line), "%s   %u s", phase, seconds);
    ui_draw_row_text(canvas->gc, line, 10, 48, 300, Regular10, theme->accent);
    snprintf(line, sizeof(line), "%s: %u mV", L("Battery", "电池", "Batterie"), mv);
    ui_draw_row_text(canvas->gc, line, 10, 88, 300, Regular10, theme->fg);
    snprintf(line, sizeof(line), "USB: %u mV", input);
    ui_draw_row_text(canvas->gc, line, 10, 114, 300, Regular10, theme->fg);
    ui_draw_footer(canvas->gc, theme, L("Esc: stop observing", "Esc 停止观察", "Échap : arrêter le suivi"));
    ui_canvas_end(canvas);
    lcd_blit(ui_canvas_pixels(canvas), SCR_320x240_565);
}

static void run(UiCanvas *canvas, Test *test, const Platform *os, CheckBattery check) {
    const volatile uint8_t *gpio = (void *)0x90000000;
    const volatile uint32_t *timer = (void *)0x900d0024;
    uint16_t last = *timer;
    unsigned elapsed = 0, drawn = ~0u;
    test->batch = os->adc[0x110 / 4];
    /* Let the OS service the ADC and the 30-second timer between reads.
       msleep would take over the OS tick timer. */
    int mask = TCT_Local_Control_Interrupts(0);
    while (test->phase < COMPLETE) {
        if (isKeyPressed(KEY_NSPIRE_ESC)) { test->phase = CANCELLED; break; }
        uint16_t now = *timer;
        elapsed += (uint16_t)(last - now);
        last = now;
        unsigned seconds = elapsed >> 15;
        if (seconds >= 60) { test->phase = TIMEOUT; break; }
        TCT_Local_Control_Interrupts(0xc0);
        unsigned mode = os->log[13] & 0xff, usb = *os->usb;
        unsigned mv = adc_mv(os, 1), input = adc_mv(os, 6);
        bool enabled = !(gpio[0x14] & 0x80);
        Phase previous = test->phase;
        if (gpio[0x10] & 0x80) test->phase = CHANGED;
        else if (!os->adc[1])
            test->phase = sample(test, os->adc[0x110 / 4], mode, usb, enabled, mv, input);
        if (test->phase < COMPLETE && (seconds != drawn || previous != test->phase)) {
            progress(canvas, test, seconds, mv, input);
            drawn = seconds;
        }
        TCT_Local_Control_Interrupts(0);
        if (previous == BEFORE && test->phase == WAIT_CHECK && check() != 0)
            test->phase = CHANGED;
        if (test->phase < COMPLETE)
            __asm__ volatile("mcr p15, 0, %0, c7, c0, 4" :: "r"(0) : "memory");
    }
    TCT_Local_Control_Interrupts(mask);
}

static void report(const Test *test) {
    char text[256];
    const char *result;
    switch (test->phase) {
        case COMPLETE: {
            int paused = median(&test->paused), restored = median(&test->restored);
            result = response(test) ? L("Clear response", "有明显升压响应", "Réponse nette") :
                L("No clear response", "未见明显升压响应", "Réponse faible");
            snprintf(text, sizeof(text), L("Before / pause / after (mV)\n%u / %d / %d\nUSB %u-%u mV\n%s (%+d mV)",
                "初始 / 暂停 / 恢复 (mV)\n%u / %d / %d\nUSB %u-%u mV\n%s (%+d mV)",
                "Avant / pause / après (mV)\n%u / %d / %d\nUSB %u-%u mV\n%s (%+d mV)"),
                median(&test->before), paused, restored, test->low, test->high, result, restored - paused);
            result = text;
            break;
        }
        case LOST_USB: result = L("USB voltage low", "USB 电压过低", "Tension USB basse"); break;
        case INVALID_ADC: result = L("Invalid ADC data", "电压采样无效", "Mesure ADC invalide"); break;
        case TIMEOUT: result = L("Incomplete cycle (60 s)", "60 秒内未采到完整周期", "Cycle incomplet (60 s)"); break;
        case CANCELLED: return;
        default: result = L("Check USB and charge mode", "请检查 USB 连接和充电模式", "Vérifiez la source USB"); break;
    }
    show_msgbox(TITLE, result);
}

int main(void) {
    ui_language_init();
    const Platform *os = battery_platform();
    CheckBattery check = check_timer(os);
    if (!check) {
        show_msgbox(TITLE, L("Unsupported OS or timer", "系统或定时器不支持", "Système ou minuterie incompatible"));
        return 1;
    }
    if (show_msgbox_2b(TITLE, L("Run the OS battery check? Keep USB connected for about 40 s.",
        "运行系统电池自检？请保持 USB 连接约 40 秒。", "Lancer le test système ? Gardez le câble USB branché environ 40 s."),
        L("Start", "开始", "Tester"), L("Cancel", "取消", "Annuler")) != 1) return 0;
    Test test = {.mode = os->log[13] & 0xff, .usb = *os->usb};
    if (test.mode != 2 && test.mode != 3) {
        test.phase = CHANGED;
        report(&test);
        return 0;
    }
    UiCanvas canvas;
    UiRefresh refresh = {0};
    if (!ui_canvas_open(&canvas)) return 1;
    if (!ui_pause_refresh(&refresh)) {
        ui_canvas_close(&canvas);
        return 1;
    }
    run(&canvas, &test, os, check);
    ui_resume_refresh(&refresh);
    ui_canvas_close(&canvas);
    wait_no_key_pressed();
    report(&test);
    refresh_osscr();
    return 0;
}
