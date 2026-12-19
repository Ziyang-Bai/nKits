#include "sleep.h"
#include "settings.h"
#include "ui.h"

#define L(en, zh, fr) ui_text(en, zh, fr)

enum { STANDBY, HIBERNATE, TIMERS };
static const char *const keys[TIMERS] = {"standby_minutes", "hibernate_hours"};
static const unsigned limits[TIMERS] = {30, 120};

typedef struct {
    uint32_t marker;
    void (*apd)(unsigned, unsigned);
    int (*alarm)(unsigned, unsigned, unsigned, unsigned);
    void (*restore[TIMERS])(unsigned);
    const uint8_t *choices;
} Timers;

/* CX II OS 6.4.0.74: TI_PM_APD_settime, TI_ALARM_add and the handheld
   settings setters for devapd and devhibernate. */
static const Timers platforms[] = {
    {0x1042aee0, (void *)0x10101f70, (void *)0x101017fc,
        {(void *)0x10063fd0, (void *)0x10063f8c}, (void *)0x114592dc},
    {0x10429ec0, (void *)0x10101d44, (void *)0x101015d0,
        {(void *)0x10064390, (void *)0x1006434c}, (void *)0x113efad4}
};

static const Timers *timers;

static bool bind_native(void) {
    if (timers) return true;
    uint32_t marker = *(volatile uint32_t *)0x10000020;
    for (unsigned i = 0; i < sizeof(platforms) / sizeof(platforms[0]); ++i) {
        const Timers *os = &platforms[i];
        if (marker != os->marker) continue;
        const uint32_t *apd = (void *)os->apd, *alarm = (void *)os->alarm;
        const uint32_t *idle = (void *)os->restore[STANDBY], *deep = (void *)os->restore[HIBERNATE];
        if (apd[0] == 0xe92d4070 && apd[42] == 0xe3a03064 &&
            alarm[0] == 0xe92d47f0 && alarm[1] == 0xe2538000 &&
            idle[0] == 0xe92d4010 && idle[6] == 0xe5c34018 &&
            deep[0] == 0xe3500005 && deep[8] == 0xe3a00002 && deep[12] == 0xe5c34019 &&
            deep[16] == idle[8] && idle[8] + 0x18 == (uintptr_t)os->choices) {
            timers = os;
            return true;
        }
    }
    return false;
}

static void apply(unsigned timer, unsigned value) {
    /* Do not change the saved handheld presets or force a power transition.
       Mode 0 respects temporary system overrides on both timers. */
    if (!value) timers->restore[timer](timers->choices[timer]);
    else if (timer == STANDBY) timers->apd(value * 60, 0);
    else timers->alarm(2, value * 3600, 0, 0);
}

bool sleep_init(const char **error) {
    *error = NULL;
    for (unsigned i = 0; i < TIMERS; ++i) {
        unsigned value = 0;
        if (!settings_number(keys[i], &value, false, error) || !value) continue;
        if (value > limits[i]) {
            *error = L("Invalid sleep interval", "休眠时间超出范围", "Délai de veille invalide");
            continue;
        }
        if (!bind_native()) { *error = "OS version unsupported"; return false; }
        apply(i, value);
    }
    return !*error;
}

void sleep_page(UiCanvas *canvas) {
    if (!bind_native()) { nconfig_error("OS version unsupported"); return; }
    const char *title = L("Automatic sleep", "自动休眠时间", "Veille automatique");
    const char *items[] = {
        L("Idle to standby", "闲置后熄屏待机", "Mise en veille après inactivité"),
        L("Standby to hibernation", "待机后深度休眠", "Veille prolongée après veille")
    };
    const char *labels[] = {
        L("Idle time (1–30 min)", "闲置时间（1–30 分钟）", "Inactivité (1–30 min)"),
        L("Standby time (1–120 h)", "待机时间（1–120 小时）", "Durée de veille (1–120 h)")
    };
    unsigned selected = 0;
    for (;;) {
        int choice = ui_menu(canvas, title, items, TIMERS, selected);
        if (choice < 0) return;
        selected = (unsigned)choice;
        const char *error;
        unsigned value = 0;
        if (!settings_number(keys[selected], &value, false, &error)) { nconfig_error(error); return; }
        int draft = value <= limits[selected] ? (int)value : 0;
        UiField fields[] = {
            {.label = labels[selected], .type = UI_FIELD_NUMBER, .value = &draft,
             .min = 0, .max = (int)limits[selected], .step = 1},
            {.label = L("0 = use handheld setting", "0 = 跟随手持设备设置", "0 = réglage de l’unité"),
             .type = UI_FIELD_LABEL}
        };
        if (!ui_form(items[selected], fields, 2) || (unsigned)draft == value) continue;
        value = (unsigned)draft;
        if (!settings_number(keys[selected], &value, true, &error)) nconfig_error(error);
        else apply(selected, value);
    }
}
