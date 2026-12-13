#include "settings_menu.h"
#include "resident.h"
#include "language.h"

#include <string.h>

#define RAM_LO 0x10000000u
#define RAM_HI 0x14000000u
#define SYST 0x73797374u

static const uint16_t theme_caption[] = {'T','h','e','m','e',' ','E','d','i','t','o','r',0};
static const uint16_t power_caption[][13] = {
    {'P','o','w','e','r',' ','o','f','f',0},
    {0x5173,0x673a,0},
    {0x00c9,'t','e','i','n','d','r','e',0}
};
static const uint16_t eject_caption[][13] = {
    {'E','j','e','c','t',' ','U','S','B',0},
    {0x5b89,0x5168,0x5f39,0x51fa,' ','U','S','B',0},
    {0x00c9,'j','e','c','t','e','r',' ','U','S','B',0}
};
static const uint16_t launcher_caption[][13] = {
    {'Q','u','i','c','k',' ','l','a','u','n','c','h',0},
    {0x5feb,0x6377,0x542f,0x52a8,0x5668,0},
    {'L','a','n','c','e','u','r',0}
};

static const struct {
    unsigned action, id;
    const char *expected;
} items[] = {
    [SETTINGS_THEME] = {3, 0x40, "Build TP Menus"},
    [SETTINGS_POWER] = {10, 0x41, "TP Mode:"},
    [SETTINGS_EJECT] = {11, 0x43, "Tablet"},
    [SETTINGS_LAUNCHER] = {12, 0x42, "Default"}
};

static unsigned caption_id(SettingsItem item, bool cx2) {
    return item == SETTINGS_THEME && !cx2 ? 0x3e : items[item].id;
}

static bool range(uintptr_t p, size_t size) {
    return !(p & 3) && p >= RAM_LO && p < RAM_HI && size <= RAM_HI - p;
}

static bool wide_equal(const uint16_t *p, const char *text) {
    while (*text && *p == (unsigned char)*text) { ++p; ++text; }
    return !*text && !*p;
}

static bool caption_find(SettingsMenu *menu, SettingsItem item, bool cx2) {
    const uint32_t *get = resident_native(e_get_res_string);
    if (!range((uintptr_t)get, 0x12c) || get[0] != 0xe92d40f0u ||
        get[5] != 0xe59f610cu || !range(get[74], 4)) return false;
    uintptr_t registry = *(const uint32_t *)(uintptr_t)get[74];
    if (!range(registry, 8 * 64)) return false;
    const uint32_t *entries = (const uint32_t *)registry;
    uintptr_t strings = 0;
    for (unsigned i = 0; i < 64 && entries[i * 2]; ++i)
        if (entries[i * 2] == SYST) { strings = entries[i * 2 + 1]; break; }
    if (!range(strings, 4)) return false;
    uint32_t count = *(const uint32_t *)strings;
    unsigned id = caption_id(item, cx2);
    if (count <= id || count > 2000 || !range(strings, (count + 1) * 4)) return false;
    volatile uint32_t *slot = (volatile uint32_t *)strings + 1 + id;
    uintptr_t base = strings + (count + 1) * 4;
    uintptr_t text = base + *slot * 2;
    if (!range(text & ~(uintptr_t)3, 64)) return false;
    menu->caption_id = id;
    if (item == SETTINGS_THEME && !cx2) return true;
    /* Only borrow the unused factory/debug captions from the TP menu. */
    if (!wide_equal((const uint16_t *)text, items[item].expected)) return false;
    menu->caption_slot = slot;
    menu->caption_old = *slot;
    const uint16_t *caption = item == SETTINGS_THEME ? theme_caption :
        item == SETTINGS_POWER ? power_caption[ui_language()] :
        item == SETTINGS_EJECT ? eject_caption[ui_language()] : launcher_caption[ui_language()];
    memcpy(menu->caption, caption, sizeof(menu->caption));
    menu->caption_new = ((uint32_t)(uintptr_t)menu->caption - (uint32_t)base) / 2;
    return true;
}

static bool menu_valid(uint32_t address, uint32_t original, bool cx2, unsigned *count) {
    unsigned limit = cx2 ? SETTINGS_LAUNCHER + 1 : SETTINGS_POWER + 1;
    if (!range(address, (49 + 5 * (limit + 1)) * 4) ||
        memcmp((const void *)(uintptr_t)address, (const void *)(uintptr_t)original, 49 * 4)) return false;
    const uint32_t *rows = (const uint32_t *)(uintptr_t)address + 49;
    unsigned seen = 0;
    for (unsigned i = 0; i <= limit; ++i, rows += 5) {
        if (!rows[0] && !rows[1] && !rows[2] && !rows[3] && !rows[4]) {
            *count = i;
            return i || address == original;
        }
        if (i == limit || rows[0] != 1 || !rows[2] || rows[4] != SYST) return false;
        unsigned item = 0;
        while (item < limit && rows[3] != items[item].action) ++item;
        if (item == limit || rows[1] != caption_id(item, cx2) || (seen & (1u << item))) return false;
        seen |= 1u << item;
    }
    return false;
}

static bool menu_find(SettingsMenu *menu, SettingsItem item) {
    uint32_t marker = *(volatile uint32_t *)0x10000020u;
    bool cx2 = marker == 0x10429ec0u || marker == 0x1042aee0u;
    if (hwtype() != 1 || is_cm || nl_ndless_rev() < 2022 ||
        (marker != 0x103b18e0u && marker != 0x103b1f80u && !cx2) ||
        (bool)is_cx2 != cx2 || (item >= SETTINGS_EJECT && !cx2)) return false;
    const uint32_t commands[] = {1, 2, 4, 5, 6, 7, 8, 9};
    const uint32_t *records = NULL;
    for (const uint32_t *p = (const uint32_t *)0x10a00000u;
         p < (const uint32_t *)0x10d00000u - 45; ++p) {
        if (p[0] != 1 || p[3] != 1 || p[4] != SYST ||
            p[5] != 1 || p[8] != 2 || p[9] != SYST) continue;
        unsigned i;
        for (i = 0; i < 8; ++i)
            if (p[i * 5] != 1 || p[i * 5 + 2] != p[2] ||
                p[i * 5 + 3] != commands[i] || p[i * 5 + 4] != SYST) break;
        if (i != 8 || p[40] || p[41] || p[42] || p[43] || p[44]) continue;
        if (!range(p[2], 0x98) || !range((uintptr_t)(p - 9), 9 * 4)) continue;
        if (records) return false;
        records = p;
    }
    if (!records) return false;
    uint32_t base = (uint32_t)(uintptr_t)(records - 9);
    volatile uint32_t *slot = NULL;
    for (uint32_t *p = (uint32_t *)0x10800000u + 87;
         p < (uint32_t *)0x10b00000u; ++p) {
        const uint32_t *q = p - 87;
        if (q[0] != 0xe92d4ff0u || q[1] != 0xe24dd00cu ||
            q[5] != 0xe59f7140u || q[7] != 0xe2876024u ||
            q[11] != 0xe5f65014u || q[15] != 0xe084a104u ||
            q[16] != 0xe087a10au) continue;
        unsigned count;
        if (!menu_valid(*p, base, cx2, &count) || slot) return false;
        slot = p;
    }
    if (!slot || !caption_find(menu, item, cx2)) return false;
    menu->slot = slot;
    menu->original = base;
    menu->item = item;
    menu->cx2 = cx2;
    return true;
}

bool settings_menu(SettingsMenu *menu, SettingsItem item, bool enabled,
                   void (*callback)(void *, unsigned, unsigned), const char **error) {
    *error = ui_text("OS Settings menu changed; no hook installed", "系统设置菜单已变更，未安装钩子。", "Menu Réglages modifié ; aucun crochet installé.");
    if ((unsigned)item >= sizeof(items) / sizeof(*items)) return false;
    if (!menu->slot && !enabled) { *error = NULL; return true; }
    if (!menu->slot && !menu_find(menu, item)) return false;
    if (menu->item != item || (enabled && !callback)) return false;
    unsigned mask = resident_lock(), count;
    uint32_t current = *menu->slot;
    bool ok = menu_valid(current, menu->original, menu->cx2, &count);
    uint32_t copy[sizeof(menu->menu) / sizeof(menu->menu[0])];
    unsigned used = 49, action = items[item].action;
    bool found = false;
    if (ok) {
        const uint32_t *source = (const uint32_t *)(uintptr_t)current;
        if (enabled != menu->enabled) memcpy(copy, source, 49 * 4);
        for (unsigned i = 0; i < count; ++i) {
            const uint32_t *row = source + 49 + i * 5;
            if (row[3] == action) {
                found = true;
                if (row[1] != menu->caption_id || row[2] != (uint32_t)(uintptr_t)callback) ok = false;
            } else {
                if (enabled != menu->enabled) memcpy(copy + used, row, 5 * 4);
                used += 5;
            }
        }
        ok = ok && found == menu->enabled;
    }
    if (menu->caption_slot)
        ok = ok && *menu->caption_slot == (menu->enabled ? menu->caption_new : menu->caption_old);
    if (ok && enabled == menu->enabled) {
        resident_unlock(mask);
        *error = NULL;
        return true;
    }
    if (ok) {
        if (enabled) {
            copy[used++] = 1;
            copy[used++] = menu->caption_id;
            copy[used++] = (uint32_t)(uintptr_t)callback;
            copy[used++] = action;
            copy[used++] = SYST;
        }
        memset(copy + used, 0, 5 * 4);
        memcpy(menu->menu, copy, (used + 5) * 4);
        if (menu->caption_slot)
            *menu->caption_slot = enabled ? menu->caption_new : menu->caption_old;
        *menu->slot = used == 49 ? menu->original : (uint32_t)(uintptr_t)menu->menu;
        menu->enabled = enabled;
    }
    resident_unlock(mask);
    if (ok) *error = NULL;
    return ok;
}
