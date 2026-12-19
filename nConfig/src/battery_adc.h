#ifndef NCONFIG_BATTERY_ADC_H
#define NCONFIG_BATTERY_ADC_H

#include <stdbool.h>
#include <stdint.h>

/* CX II OS 6.4.0.74: ADC driver state, charge log and USB source. */
typedef struct {
    uint32_t marker;
    volatile uint32_t *entry;
    const volatile uint32_t *adc, *log;
    const volatile uint8_t *usb;
} Platform;

static const Platform platforms[] = {
    {0x1042aee0, (void *)0x10032a48, (void *)0x10c581b0, (void *)0x113f6f04, (void *)0x1130e69c},
    {0x10429ec0, (void *)0x10032938, (void *)0x10bef840, (void *)0x1138d704, (void *)0x112a5d2c}
};

static inline const Platform *battery_platform(void) {
    uint32_t marker = *(volatile uint32_t *)0x10000020;
    for (unsigned i = 0; i < sizeof(platforms) / sizeof(platforms[0]); ++i)
        if (platforms[i].marker == marker) return &platforms[i];
    return 0;
}

/* ADC Status uses the last completed batch, unlike BattMon, which can hold
   the same value throughout a charge cycle. Apply the OS's two-point trim
   without calling its blocking driver entry from the refresh callback. */
static inline unsigned adc_mv(const Platform *os, unsigned channel) {
    const volatile uint32_t *adc = os->adc;
    unsigned pin = adc[11 + channel];
    if (!adc[0x25c / 4] || pin >= 8) return 0;
    unsigned raw = adc[0x8c / 4 + 4 * pin];
    unsigned scaled = raw * adc[3 + channel] / 1000;
    int mv = (scaled * ((adc[2] & 0xff) == 1 ? 2443 : 3225) + 500) / 1000;
    int low = adc[19 + 2 * channel], high = adc[20 + 2 * channel];
    if (high <= low) return 0;
    mv = 3000 + (mv - low) * 1000 / (high - low);
    return mv > 0 && mv <= 9999 ? (unsigned)mv : 0;
}

static inline bool cell_voltage(unsigned mv) {
    return mv >= 3000 && mv <= 4500;
}

#endif
