#ifndef NKITS_SETTINGS_MENU_H
#define NKITS_SETTINGS_MENU_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    SETTINGS_THEME,
    SETTINGS_POWER,
    SETTINGS_EJECT,
    SETTINGS_LAUNCHER
} SettingsItem;

/* The owner and its callback image stay resident, including after disabling. */
typedef struct {
    volatile uint32_t *slot;
    uint32_t original;
    uint32_t menu[74];
    volatile uint32_t *caption_slot;
    uint32_t caption_old, caption_new;
    uint16_t caption[13];
    unsigned caption_id;
    SettingsItem item;
    bool enabled, cx2;
} SettingsMenu;

bool settings_menu(SettingsMenu *menu, SettingsItem item, bool enabled,
                   void (*callback)(void *, unsigned, unsigned), const char **error);

#endif
