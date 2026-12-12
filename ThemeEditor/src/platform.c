#include "platform.h"
#include "resident.h"
#include "common/ui.h"

#include <string.h>

#define RAM_LO 0x10000000u
#define RAM_HI 0x14000000u

static bool range(uintptr_t p, size_t size) {
    return !(p & 3) && p >= RAM_LO && p < RAM_HI && size <= RAM_HI - p;
}

static bool wide_equal(const uint16_t *p, const char *text) {
    while (*text && *p == (unsigned char)*text) { ++p; ++text; }
    return !*text && !*p;
}

/* Both accessors bound-check the index and then load from the table literal.
   CX selects one of two columns; CX II removed the monochrome column. */
static bool accessor(uintptr_t table, unsigned count, bool cx2) {
    for (const uint32_t *p = (const uint32_t *)0x10001000u;
         p < (const uint32_t *)0x10a80000u; ++p) {
        if (*p != table) continue;
        if (cx2) {
            const uint32_t *q = p - 17;
            if (q[0] == 0xe92d4008u && q[1] == 0xe59f3028u &&
                q[2] == 0xe1500003u && q[3] == 0x9a000005u &&
                q[10] == 0xe59f1014u && q[11] == 0xe7910100u &&
                q[12] == 0xe8bd8008u && q[13] == count - 1) return true;
        } else {
            const uint32_t *q = p - 23;
            if (q[0] == 0xe59f3044u && q[1] == 0xe92d4010u &&
                q[2] == 0xe1500003u && q[4] == 0x9a000005u &&
                q[12] == 0xe59f1024u && q[13] == 0xe3500000u &&
                q[14] == 0x13a00004u && q[15] == 0x03a00000u &&
                q[16] == 0xe0804184u && q[17] == 0xe7940001u &&
                q[18] == 0xe8bd8010u && q[19] == count - 1) return true;
        }
    }
    return false;
}

bool theme_platform_open(ThemePlatform *platform, Theme *theme, const char **error) {
    uint32_t marker = *(volatile uint32_t *)0x10000020u;
    bool cx2 = marker == 0x10429ec0u || marker == 0x1042aee0u;
    const uint16_t *names = NULL;
    *error = ui_text("Unsupported OS theme table", "不支持此系统的主题表。", "Table de thème système non prise en charge.");
    if (hwtype() != 1 || is_cm || nl_ndless_rev() < 2022 ||
        (marker != 0x103b18e0u && marker != 0x103b1f80u && !cx2) ||
        (bool)is_cx2 != cx2) return false;
    memset(theme, 0, sizeof(*theme));
    for (const uint32_t *p = (const uint32_t *)0x10800000u;
         p < (const uint32_t *)0x11000000u; ++p) {
        if (*p == 0x00690044u && wide_equal((const uint16_t *)p, "DialogFillBackgroundScratchapps")) {
            if (names) return false;
            names = (const uint16_t *)p;
        }
    }
    if (!names) return false;
    const uint16_t *p = names;
    while (theme->count < THEME_MAX_ITEMS) {
        char *name = theme->names[theme->count];
        unsigned len = 0;
        while (range((uintptr_t)p & ~(uintptr_t)3, 4) && *p && len < THEME_NAME_SIZE - 1) {
            unsigned c = *p++;
            if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                  (c >= '0' && c <= '9') || c == '_')) return false;
            name[len++] = (char)c;
        }
        if (!len || *p || len == THEME_NAME_SIZE - 1) return false;
        ++theme->count;
        if (!strcmp(name, "NoItemUsed")) break;
        p = (const uint16_t *)(((uintptr_t)(p + 1) + 3) & ~(uintptr_t)3);
    }
    unsigned color_count = cx2 ? 454u : 399u;
    if (theme->count > color_count ||
        strcmp(theme->names[theme->count - 1], "NoItemUsed") ||
        strcmp(theme->names[1], "DialogFillBackground") ||
        strcmp(theme->names[2], "ShadowFirstLine")) return false;
    unsigned stride = cx2 ? 1 : 2;
    /* The accessor includes trailing unnamed colors; edit the named prefix. */
    uintptr_t table = (uintptr_t)names - color_count * stride * sizeof(uint32_t);
    if (!range(table, color_count * stride * 4) || !accessor(table, color_count, cx2)) return false;
    platform->palette = (volatile uint32_t *)table;
    platform->stride = stride;
    platform->marker = marker;
    theme_platform_read(platform, theme);
    *error = NULL;
    return true;
}

void theme_platform_read(const ThemePlatform *platform, Theme *theme) {
    for (unsigned i = 0; i < theme->count; ++i) {
        uint32_t color = platform->palette[i * platform->stride];
        theme->colors[i][0] = color;
        theme->colors[i][1] = platform->stride == 2 ? platform->palette[i * 2 + 1] : color;
    }
}

void theme_platform_apply(const ThemePlatform *platform, const Theme *theme) {
    unsigned mask = resident_lock();
    for (unsigned i = 0; i < theme->count; ++i) {
        platform->palette[i * platform->stride] = theme->colors[i][platform->stride == 1];
        if (platform->stride == 2) platform->palette[i * 2 + 1] = theme->colors[i][1];
    }
    resident_unlock(mask);
}

