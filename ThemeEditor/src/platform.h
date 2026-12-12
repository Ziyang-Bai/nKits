#ifndef NKITS_THEME_PLATFORM_H
#define NKITS_THEME_PLATFORM_H

#include "theme.h"
#include "common/settings_menu.h"

typedef struct {
    volatile uint32_t *palette;
    unsigned stride;
    uint32_t marker;
    SettingsMenu menu;
} ThemePlatform;

bool theme_platform_open(ThemePlatform *platform, Theme *theme, const char **error);
void theme_platform_read(const ThemePlatform *platform, Theme *theme);
void theme_platform_apply(const ThemePlatform *platform, const Theme *theme);

#endif
