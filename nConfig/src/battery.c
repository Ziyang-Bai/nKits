#include "battery.h"
#include "battery_adc.h"
#include "settings.h"
#include "ui.h"
#include "common/repeat.h"
#include "common/resident.h"
#include "resident_build.h"

#include <stdio.h>

#define L(en, zh, fr) ui_text(en, zh, fr)
#define BATTERY_ID 0x6e434254u
#define BATTERY_KEY "battery_tooltip"
#define MONITOR_KEY "battery_monitor"
#define SAMPLES 180
#define INTERVAL 60
#define MAX_GAP 90
#define JUMP 0xe51ff004u

typedef struct {
    uint32_t time;
    uint16_t mv;
    uint8_t mode, usb;
    uint16_t input;
} Sample;

typedef int (*Format)(char *, size_t, const char *, ...);

typedef struct {
    const Platform *os;
    uint32_t original[4];
    uint16_t *(*target)(void);
    void *(*resize)(void *, size_t);
    Format format;
    bool enabled, monitoring;
    Sample latest;
    uint32_t checked, offset;
    unsigned total, readings, low, high;
    unsigned next, count;
    Sample samples[SAMPLES];
} Battery;

static Battery storage, *state;
static bool retained;

static const char *charge_mode(unsigned mode, unsigned usb) {
    switch (mode) {
        case 0: return ui_text("No battery", "无电池", "Sans batterie");
        case 1: return ui_text("Charge off", "充电关闭", "Charge arrêtée");
        case 2: return usb == 2 ? "USB (PC)" : "USB";
        case 3: return ui_text("Wall adapter", "电源适配器", "Adaptateur secteur");
        case 4: return ui_text("Dock", "底座", "Station");
        case 5: return "CTB";
        case 6: return ui_text("Battery check", "电池检测", "Test batterie");
        default: return "?";
    }
}

static const char *voltage(char text[8], unsigned mv) {
    if (!mv) return "—";
    storage.format(text, 8, "%u mV", mv);
    return text;
}

/* OS 6.4 uses overlapping voltage bands. Interpolate between their
   midpoints, with the empty and full transitions as endpoints. */
static unsigned estimated_percent(unsigned mv) {
    static const struct { uint16_t mv, percent; } levels[] = {
        {3400, 0}, {3575, 2}, {3650, 10}, {3745, 25}, {3820, 50}, {3900, 75}, {4000, 100}
    };
    if (mv <= levels[0].mv) return 0;
    for (unsigned i = 1; i < sizeof(levels) / sizeof(levels[0]); ++i) {
        if (mv > levels[i].mv) continue;
        unsigned span = levels[i].mv - levels[i - 1].mv;
        unsigned rise = levels[i].percent - levels[i - 1].percent;
        return levels[i - 1].percent + ((mv - levels[i - 1].mv) * rise + span / 2) / span;
    }
    return 100;
}

static const Sample *previous(const Battery *battery, unsigned age) {
    return &battery->samples[(battery->next + SAMPLES - age - 1) % SAMPLES];
}

static bool same_source(const Sample *a, const Sample *b) {
    return a->mode == b->mode && a->usb == b->usb &&
           (a->input > 4100) == (b->input > 4100);
}

static void record(Battery *battery, Sample point) {
    const Sample *last = &battery->latest;
    /* USB clock sync can move the RTC backwards during a sampling interval. */
    if (point.time < battery->checked) battery->offset += battery->checked - point.time;
    battery->checked = point.time;
    point.time += battery->offset;
    if ((battery->count || !battery->monitoring) && point.time - last->time <= MAX_GAP &&
        same_source(&point, last) && !!point.mv == !!last->mv) {
        if (!battery->readings || point.mv < battery->low) battery->low = point.mv;
        if (!battery->readings || point.mv > battery->high) battery->high = point.mv;
        battery->total += point.mv;
        ++battery->readings;
        if (point.time - last->time < INTERVAL) return;
        if (battery->readings > 2) {
            unsigned n = battery->readings - 2;
            point.mv = (battery->total - battery->low - battery->high + n / 2) / n;
        }
    }
    battery->readings = battery->total = 0;
    battery->latest = point;
    if (!battery->monitoring) return;
    while (battery->count && point.time - previous(battery, battery->count - 1)->time > SAMPLES * INTERVAL)
        --battery->count;
    battery->samples[battery->next] = point;
    battery->next = (battery->next + 1) % SAMPLES;
    if (battery->count < SAMPLES) ++battery->count;
}

static Sample read_adc(const Platform *os, uint32_t now) {
    unsigned mode = os->log[13] & 0xff;
    unsigned mv = mode ? adc_mv(os, 1) : 0;
    return (Sample){now, cell_voltage(mv) ? mv : 0, mode, mode == 2 ? *os->usb : 0,
                    mode == 2 || mode == 3 ? adc_mv(os, 6) : 0};
}

static bool tick(void *context) {
    Battery *battery = context;
    if (battery->monitoring || battery->enabled) {
        unsigned mask = resident_lock();
        uint32_t now = resident_seconds();
        if (now != battery->checked) record(battery, read_adc(battery->os, now));
        resident_unlock(mask);
    }
    return false;
}

/* Only use an uninterrupted discharge. Exclude the flat 100% band, pauses
   and abrupt changes of load. A single voltage step isn't a trend. */
static unsigned minutes_left(const Battery *battery) {
    const Sample *last = previous(battery, 0), *first = last;
    if (last->mode != 1 || last->mv > 4000 || last->mv <= 3400) return 0;
    unsigned age = 0;
    while (age + 1 < battery->count) {
        const Sample *older = previous(battery, age + 1);
        if (older->mode != 1 || older->mv > 4000 || older->mv <= 3400 ||
            first->time - older->time > MAX_GAP || older->mv + 5 < first->mv ||
            older->mv > first->mv + 25) break;
        first = older;
        ++age;
    }
    unsigned elapsed = last->time - first->time;
    if (age < 15 || elapsed < 15 * 60 || first->mv < last->mv + 10) return 0;
    unsigned start = estimated_percent(first->mv), end = estimated_percent(last->mv);
    unsigned early = previous(battery, age - age / 3)->mv, late = previous(battery, age / 3)->mv;
    if (start < end + 3 || early <= late || estimated_percent(late) <= end ||
        estimated_percent(early) >= start) return 0;
    unsigned seconds = elapsed * end / (start - end);
    return (seconds + 30) / 60;
}

static unsigned mean3(const Battery *battery, unsigned age) {
    return (previous(battery, age)->mv + previous(battery, age + 1)->mv +
            previous(battery, age + 2)->mv + 1) / 3;
}

static const char *status(const Battery *battery, char text[80], Format format) {
    const Sample *last = previous(battery, 0);
    const char *waiting = L("Collecting data", "采集中", "Collecte en cours");
    if (!last->mv) return "—";
    if (last->mode == 1) {
        if (last->mv <= 3400) return "—";
        unsigned minutes = minutes_left(battery);
        if (!minutes) return waiting;
        format(text, 80, L("Runtime: ~%u h %02u min", "预计续航：约 %u 小时 %02u 分", "Autonomie : ~%u h %02u min"),
               minutes / 60, minutes % 60);
        return text;
    }
    if (last->mode != 2 && last->mode != 3) return "—";
    if (!last->input) return L("USB unavailable", "USB 电压不可用", "Tension USB indisponible");
    if (last->input <= 4100) return L("Low USB voltage", "USB 输入电压偏低", "Tension USB faible");
    if (battery->count < 13) return waiting;
    for (unsigned i = 1; i <= 12; ++i) {
        const Sample *older = previous(battery, i);
        if (!older->mv || !same_source(last, older) ||
            previous(battery, i - 1)->time - older->time > MAX_GAP) return waiting;
    }
    /* Compare three-minute means. A single step at plug-in or a load
       change must not qualify as sustained growth. */
    int start = mean3(battery, 10), end = mean3(battery, 0);
    int early = (int)mean3(battery, 7) - start, late = end - (int)mean3(battery, 3);
    int delta = end - start;
    const char *trend = delta >= 10 && early >= 3 && late >= 3 ?
        L("Rising", "电压持续上升", "En hausse") :
        delta <= -10 && early <= -3 && late <= -3 ?
        L("Falling", "电压持续下降", "En baisse") :
        L("No clear rise", "未见持续升压", "Hausse incertaine");
    unsigned elapsed = previous(battery, 1)->time - previous(battery, 11)->time;
    format(text, 80, L("%s  %u min: %+d mV", "%s  %u 分钟：%+d mV", "%s  %u min : %+d mV"),
           trend, (elapsed + 30) / 60, delta);
    return text;
}

static uint16_t *tooltip(void) {
    uint16_t *(*original)(void) = (void *)storage.original;
    uint16_t *text = original();
    if (!text) return NULL;

    const Platform *os = storage.os;
    unsigned mask = resident_lock();
    Sample current = read_adc(os, resident_seconds());
    if (storage.checked != current.time) record(&storage, current);
    unsigned average = storage.latest.mv;
    char summary[80];
    const char *trend = storage.monitoring ? status(&storage, summary, storage.format) : "";
    resident_unlock(mask);

    bool usb = current.mode == 2 || current.mode == 3;
    char details[256], a[8], b[8], c[8], estimate[8] = "—";
    if (average && current.mv)
        storage.format(estimate, sizeof(estimate), "~%u%%", estimated_percent(average));
    storage.format(details, sizeof(details),
        L("\n%s   Est.: %s\nBattery: %s   Avg: %s%s%s%s%s",
          "\n%s   估算：%s\n电池：%s   均值：%s%s%s%s%s",
          "\n%s   Est. : %s\nBatterie : %s   Moy. : %s%s%s%s%s"),
        charge_mode(current.mode, current.usb), estimate, voltage(a, current.mv), voltage(b, average),
        usb ? "\nUSB: " : "", usb ? voltage(c, current.input) : "", *trend ? "\n" : "", trend);

    size_t length = 0;
    while (text[length]) ++length;
    uint16_t *expanded = storage.resize(text, (length + sizeof(details)) * sizeof(*text));
    if (!expanded) return text;
    ui_utf8_to_u16(details, expanded + length, sizeof(details));
    return expanded;
}

static bool install(const char **error) {
    if (state) return true;
    state = resident_find(BATTERY_ID, NKITS_BUILD_ID, sizeof(storage), error);
    if (*error || state) return state != NULL;
    const Platform *os = battery_platform();
    if (!os || os->entry[0] != 0xe92d4070 || os->entry[1] != 0xe24dd018 ||
        os->entry[2] != 0xe28d4004) {
        *error = "Battery tooltip unsupported";
        return false;
    }
    /* Run the original prologue and resume the OS's localized tooltip. */
    storage = (Battery){.os = os, .target = tooltip,
        .original = {os->entry[0], os->entry[1], JUMP, (uintptr_t)(os->entry + 2)}};
    bool fresh;
    state = resident_install(BATTERY_ID, NKITS_BUILD_ID, &storage, sizeof(storage),
                             tick, NULL, &fresh, error);
    if (!state) return false;
    if (fresh) {
        retained = true;
        state->resize = resident_native(e_realloc);
        state->format = resident_native(e_snprintf);
    }
    return true;
}

static bool apply(bool enabled, const char **error) {
    if (!state && !enabled) return true;
    if (!install(error)) return false;
    if (enabled && (!state->resize || !state->format)) {
        *error = "Battery tooltip unsupported";
        return false;
    }
    volatile uint32_t *entry = state->os->entry;
    unsigned mask = resident_lock();
    if (entry[0] != (state->enabled ? JUMP : state->original[0]) ||
        entry[1] != (state->enabled ? (uintptr_t)state->target : state->original[1])) {
        resident_unlock(mask);
        *error = "Battery tooltip changed; restart calculator";
        return false;
    }
    if (enabled != state->enabled) {
        entry[1] = enabled ? (uintptr_t)state->target : state->original[1];
        entry[0] = enabled ? JUMP : state->original[0];
        clear_cache();
        state->enabled = enabled;
    }
    resident_unlock(mask);
    return true;
}

static void monitor(bool enabled) {
    unsigned mask = resident_lock();
    if (enabled != state->monitoring) {
        state->monitoring = enabled;
        state->count = state->readings = state->total = 0;
        state->latest = (Sample){0};
        if (enabled) record(state, read_adc(state->os, resident_seconds()));
    }
    resident_unlock(mask);
}

bool battery_init(const char **error) {
    *error = NULL;
    bool enabled = false, monitoring = false;
    if (!settings_flag(BATTERY_KEY, &enabled, false, error) ||
        !settings_flag(MONITOR_KEY, &monitoring, false, error)) return false;
    if (!enabled && !monitoring) return true;
    if (!install(error)) return false;
    monitor(monitoring);
    return apply(enabled, error);
}

bool battery_enabled(void) {
    return state && state->enabled;
}

bool battery_retained(void) {
    return retained;
}

bool battery_set_enabled(bool enabled, const char **error) {
    *error = NULL;
    bool previous = battery_enabled();
    if (!apply(enabled, error)) return false;
    if (settings_flag(BATTERY_KEY, &enabled, true, error)) return true;
    apply(previous, error);
    return false;
}

static void chart(Gc gc, const Sample *samples, unsigned count, unsigned selected,
                  const char *summary, const char *title) {
    const UiTheme *theme = ui_themes;
    const Sample *point = samples + selected;
    const char *legend[] = {L("Off", "关闭", "Arrêt"), "USB", L("Wall", "适配器", "Secteur"),
                            L("Dock", "底座", "Station"), L("Other", "其他", "Autre")};
    static const int colors[] = {0x005bbb, 0x008540, 0xd75d00, 0x783ca5, 0x777777};
    ui_draw_header(gc, theme, title);
    unsigned age = samples->time - point->time;
    char line[96], value[32] = "—", input[20] = "";
    if (point->mv) snprintf(value, sizeof(value), "%u mV  ~%u%%", point->mv, estimated_percent(point->mv));
    if (point->input) snprintf(input, sizeof(input), "  %u mV", point->input);
    snprintf(line, sizeof(line), "%s%u:%02u  %s  %s%s", age ? "-" : "", age / 60, age % 60, value,
             charge_mode(point->mode, point->usb), input);
    ui_draw_row_text(gc, line, 8, 29, 304, Regular9, theme->fg);
    ui_draw_row_text(gc, summary, 8, 49, 304, Regular10, theme->accent);

    unsigned low = 4500, high = 0;
    for (unsigned i = 0; i < count; ++i) {
        unsigned mv = samples[i].mv;
        if (mv && mv < low) low = mv;
        if (mv > high) high = mv;
    }
    enum { LEFT = 48, RIGHT = 309, TOP = 80, BOTTOM = 148 };
    if (high) {
        low = low < 3400 ? 3000 : 3400;
        high = high > 4200 ? 4500 : 4200;
        for (unsigned i = 0; i < 3; ++i) {
            int y = TOP + i * (BOTTOM - TOP) / 2;
            snprintf(line, sizeof(line), "%u", high - i * (high - low) / 2);
            ui_draw_row_text(gc, line, 8, y - 8, 39, Regular9, theme->muted);
            ui_fill(gc, LEFT, y, RIGHT - LEFT + 1, 1, theme->highlight_bg);
        }
    } else {
        ui_draw_row_text(gc, L("Voltage unavailable", "电压读数不可用", "Tension indisponible"),
                         LEFT, 104, RIGHT - LEFT, Regular10, theme->muted);
    }
    unsigned span = samples->time - samples[count - 1].time;
    if (span < 15 * 60) span = 15 * 60;
    int x = RIGHT, y = 0;
    for (unsigned i = 0; i < count; ++i) {
        const Sample *s = &samples[i];
        int px = RIGHT - (samples->time - s->time) * (RIGHT - LEFT) / span;
        bool connected = i && samples[i - 1].time - s->time <= MAX_GAP;
        unsigned mode = s->mode >= 1 && s->mode <= 4 ? s->mode - 1 : 4;
        ui_fill(gc, px, 157, connected && x > px ? x - px : 1, 8, colors[mode]);
        if (i == selected) ui_fill(gc, px, TOP, 1, BOTTOM - TOP + 7, theme->muted);
        if (s->mv) {
            int py = BOTTOM - (s->mv - low) * (BOTTOM - TOP) / (high - low);
            int rgb = theme->accent;
            if (connected && samples[i - 1].mv && same_source(s, &samples[i - 1])) {
                gui_gc_setColorRGB(gc, rgb >> 16, (rgb >> 8) & 255, rgb & 255);
                gui_gc_drawLine(gc, px, py, x, y);
            }
            if (i == selected) ui_fill(gc, px - 2, py - 2, 5, 5, theme->fg);
            else ui_fill(gc, px, py, 1, 1, rgb);
            y = py;
        }
        x = px;
    }
    snprintf(line, sizeof(line), "-%u:%02u", span / 60, span % 60);
    ui_draw_row_text(gc, line, LEFT, 168, 80, Regular9, theme->muted);
    ui_draw_row_text(gc, L("min:sec", "分:秒", "min:s"), 145, 168, 72, Regular9, theme->muted);
    ui_draw_row_text(gc, "0:00", RIGHT - 28, 168, 38, Regular9, theme->muted);
    for (unsigned i = 0; i < 5; ++i) {
        int left = 6 + 63 * i;
        ui_fill(gc, left, 197, 7, 7, colors[i]);
        ui_draw_row_text(gc, legend[i], left + 10, 192, 52, Regular9, theme->fg);
    }
    ui_draw_footer(gc, theme, L("Left/Right: samples  Esc: back", "左右查看采样点  Esc 返回",
                                "Gauche/Droite : mesures  Échap : retour"));
}

static void history(UiCanvas *canvas, const char *title) {
    Sample samples[SAMPLES];
    /* Foreground key polling masks OS timers. Show a snapshot rather than
       timestamping the same ADC batch repeatedly while the chart is open. */
    char text[80];
    unsigned mask = resident_lock();
    unsigned count = state->count;
    for (unsigned i = 0; i < count; ++i) samples[i] = *previous(state, i);
    const char *summary = status(state, text, snprintf);
    resident_unlock(mask);

    unsigned selected = 0;
    KeyRepeat repeat = {0};
    bool redraw = true;
    wait_no_key_pressed();
    while (!isKeyPressed(KEY_NSPIRE_ESC)) {
        int key = isKeyPressed(KEY_NSPIRE_LEFT) ? 1 : isKeyPressed(KEY_NSPIRE_RIGHT) ? 2 : 0;
        if (key_repeat(&repeat, key, true, 20)) {
            if (key == 1 && selected + 1 < count) { ++selected; redraw = true; }
            if (key == 2 && selected) { --selected; redraw = true; }
        }
        if (redraw) {
            ui_canvas_begin(canvas);
            chart(canvas->gc, samples, count, selected, summary, title);
            ui_canvas_end(canvas);
            lcd_blit(ui_canvas_pixels(canvas), SCR_320x240_565);
            redraw = false;
        }
        msleep(20);
    }
    wait_no_key_pressed();
}

void battery_page(UiCanvas *canvas) {
    const char *title = L("Battery monitor", "电池监视器", "Moniteur de batterie");
    unsigned selected = 0;
    for (;;) {
        bool on = state && state->monitoring;
        const char *items[] = {
            L("Voltage trend and runtime", "电压趋势与预计续航", "Tension et autonomie"),
            on ? L("Stop and clear history", "停用并清空历史", "Arrêter et effacer l’historique") :
                 L("Enable monitoring", "启用监视", "Activer le suivi"),
            L("How it works", "使用说明", "Fonctionnement"),
            L("Back", "返回", "Retour")
        };
        int choice = ui_menu(canvas, title, items, 4, selected);
        if (choice < 0 || choice == 3) return;
        selected = (unsigned)choice;
        if (choice == 0 && on) history(canvas, title);
        else if (choice == 1) {
            const char *error = NULL;
            bool enabled = !on;
            if (!install(&error) || !settings_flag(MONITOR_KEY, &enabled, true, &error))
                nconfig_error(error);
            else {
                monitor(enabled);
                selected = 0;
            }
        } else {
            ui_message(title, L(
                "Return to the OS to record one average per minute for up to 3 h. Reopen after 12 min on USB to check for a sustained voltage rise. Load affects voltage. Current is not measured. Runtime needs 15 min of steady discharge.",
                "启用后回到系统，每分钟记录一次平均电压，最多保留 3 小时。连续接电 12 分钟后重新打开，查看电池电压是否持续上升。电压受负载影响，无法直接测量电流。稳定放电 15 分钟后估算续航。",
                "Revenez au système pour enregistrer une moyenne par minute pendant 3 h. Après 12 min sur USB, vérifiez la hausse de tension. La consommation influe sur la tension. Courant non mesuré. Autonomie après 15 min de décharge régulière."));
            wait_no_key_pressed();
        }
    }
}
