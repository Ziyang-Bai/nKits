#include "settings_menu.h"
#include "resident.h"
#include "language.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/mman.h>
#endif

#define SYST 0x73797374u
#define ORIGINAL 0x10a01000u
#define STRINGS 0x10101000u
#define STRING_COUNT 1062u

int is_cm, is_cx2;
static unsigned irq;
static UiLanguage language;
static SettingsMenu *owners;
static volatile uint32_t *slot;
static uint32_t native[54];
static uint32_t captions[STRING_COUNT];

int hwtype(void) { return 1; }
unsigned nl_ndless_rev(void) { return 2022; }
unsigned resident_lock(void) { unsigned old = irq; irq |= 0xc0; return old; }
void resident_unlock(unsigned mask) { irq = mask; }
void *resident_native(unsigned syscall) {
    assert(syscall == e_get_res_string);
    return (void *)0x10003000u;
}
UiLanguage ui_language(void) { return language; }
const char *ui_text(const char *english, const char *chinese, const char *french) {
    (void)chinese; (void)french;
    return english;
}

static void theme_action(void *state, unsigned command, unsigned value) {
    *(unsigned *)state = command + value;
}
static void power_action(void *state, unsigned command, unsigned value) {
    *(unsigned *)state = command - value;
}
static void eject_action(void *state, unsigned command, unsigned value) {
    *(unsigned *)state = command ^ value;
}
static void launcher_action(void *state, unsigned command, unsigned value) {
    *(unsigned *)state = command | value;
}
static void (*const actions[])(void *, unsigned, unsigned) = {
    theme_action, power_action, eject_action, launcher_action
};

static void text(uint16_t *destination, const char *source) {
    while (*source) *destination++ = (unsigned char)*source++;
    *destination = 0;
}

static void fixture(uint32_t marker) {
    memset((void *)0x10000000u, 0, 0x4000);
    memset((void *)0x10100000u, 0, 0x20000);
    memset((void *)0x10801000u, 0, 512);
    memset((void *)ORIGINAL, 0, 74 * 4);
    memset((void *)0x12000000u, 0, 4 * sizeof(SettingsMenu));
    *(uint32_t *)0x10000020u = marker;
    is_cx2 = marker == 0x10429ec0u || marker == 0x1042aee0u;
    is_cm = 0;
    irq = 0x40;
    language = UI_ENGLISH;
    owners = (SettingsMenu *)0x12000000u;
    uint32_t *menu = (uint32_t *)ORIGINAL;
    for (unsigned i = 0; i < 9; ++i) menu[i] = 0x12340000u + i;
    const unsigned commands[] = {1, 2, 4, 5, 6, 7, 8, 9};
    for (unsigned i = 0; i < 8; ++i) {
        uint32_t *row = menu + 9 + i * 5;
        row[0] = 1;
        row[1] = 0x20 + i;
        row[2] = 0x10010000u;
        row[3] = commands[i];
        row[4] = SYST;
    }
    memcpy(native, menu, sizeof(native));
    uint32_t *code = (uint32_t *)0x10801000u;
    code[0] = 0xe92d4ff0u; code[1] = 0xe24dd00cu;
    code[5] = 0xe59f7140u; code[7] = 0xe2876024u;
    code[11] = 0xe5f65014u; code[15] = 0xe084a104u; code[16] = 0xe087a10au;
    slot = code + 87;
    *slot = ORIGINAL;
    uint32_t *get = (uint32_t *)0x10003000u;
    get[0] = 0xe92d40f0u; get[5] = 0xe59f610cu; get[74] = 0x10100000u;
    *(uint32_t *)0x10100000u = 0x10100100u;
    uint32_t *registry = (uint32_t *)0x10100100u;
    registry[0] = SYST; registry[1] = STRINGS;
    uint32_t *strings = (uint32_t *)STRINGS;
    strings[0] = STRING_COUNT;
    uint16_t *base = (uint16_t *)(strings + 1 + STRING_COUNT);
    for (unsigned i = 0; i < STRING_COUNT; ++i) {
        strings[1 + i] = i * 32;
        text(base + i * 32, "native caption");
    }
    text(base + 0x3e * 32, "Theme Editor");
    text(base + 0x40 * 32, "Build TP Menus");
    text(base + 0x41 * 32, "TP Mode:");
    text(base + 0x42 * 32, "Default");
    text(base + 0x43 * 32, "Tablet");
    memcpy(captions, strings + 1, sizeof(captions));
}

static void verify(bool theme, bool power) {
    const uint32_t *menu = (const uint32_t *)(uintptr_t)*slot;
    assert(!memcmp(menu, native, 49 * 4));
    assert(!memcmp((const void *)ORIGINAL, native, sizeof(native)));
    bool eject = owners[SETTINGS_EJECT].enabled;
    bool launcher = owners[SETTINGS_LAUNCHER].enabled;
    unsigned count = (unsigned)theme + (unsigned)power + (unsigned)eject + (unsigned)launcher, seen = 0;
    const bool enabled[] = {theme, power, eject, launcher};
    const unsigned ids[] = {is_cx2 ? 0x40u : 0x3eu, 0x41, 0x43, 0x42};
    for (unsigned i = 0; i < count; ++i) {
        const uint32_t *row = menu + 49 + i * 5;
        assert(row[3] == 3 || (row[3] >= 10 && row[3] <= 12));
        unsigned item = row[3] == 3 ? SETTINGS_THEME : row[3] - 9;
        assert(enabled[item]);
        assert(!(seen & (1u << item)));
        seen |= 1u << item;
        assert(row[0] == 1 && row[4] == SYST);
        assert(row[1] == ids[item]);
        assert(row[2] == (uint32_t)(uintptr_t)actions[item]);
    }
    assert(seen == ((unsigned)theme | ((unsigned)power << 1) | ((unsigned)eject << 2) |
                    ((unsigned)launcher << 3)));
    const uint32_t *end = menu + 49 + count * 5;
    for (unsigned i = 0; i < 5; ++i) assert(!end[i]);
    if (!count) assert(*slot == ORIGINAL);
    for (unsigned i = 0; i < STRING_COUNT; ++i) {
        uint32_t expected = captions[i];
        if (theme && is_cx2 && i == 0x40) expected = owners[SETTINGS_THEME].caption_new;
        if (power && i == 0x41) expected = owners[SETTINGS_POWER].caption_new;
        if (eject && i == 0x43) expected = owners[SETTINGS_EJECT].caption_new;
        if (launcher && i == 0x42) expected = owners[SETTINGS_LAUNCHER].caption_new;
        assert(((uint32_t *)STRINGS)[1 + i] == expected);
    }
    if (theme && is_cx2) {
        uint16_t expected[13];
        text(expected, "Theme Editor");
        assert(!memcmp(owners[SETTINGS_THEME].caption, expected, sizeof(expected)));
    }
    assert(irq == 0x40);
    if (power) {
        static const uint16_t expected[][13] = {
            {'P','o','w','e','r',' ','o','f','f',0},
            {0x5173,0x673a,0},
            {0x00c9,'t','e','i','n','d','r','e',0}
        };
        assert(!memcmp(owners[SETTINGS_POWER].caption, expected[language], sizeof(expected[language])));
    }
}

static void toggle(SettingsItem item, bool enabled, bool theme, bool power) {
    const char *error = "unchanged";
    assert(settings_menu(owners + item, item, enabled, actions[item], &error));
    assert(!error && owners[item].enabled == enabled);
    verify(theme, power);
}

static void orders(uint32_t marker, SettingsItem first, SettingsItem removed) {
    fixture(marker);
    toggle(SETTINGS_THEME, false, false, false);
    toggle(SETTINGS_POWER, false, false, false);
    for (unsigned repeat = 0; repeat < 3; ++repeat) {
        toggle(first, true, first == SETTINGS_THEME, first == SETTINGS_POWER);
        toggle(first, true, first == SETTINGS_THEME, first == SETTINGS_POWER);
        SettingsItem second = first == SETTINGS_THEME ? SETTINGS_POWER : SETTINGS_THEME;
        toggle(second, true, true, true);
        uint32_t saved[64];
        memcpy(saved, owners[first].menu, sizeof(saved));
        toggle(second, true, true, true);
        assert(!memcmp(saved, owners[first].menu, sizeof(saved)));
        uint32_t current = *slot;
        memcpy(saved, (const void *)(uintptr_t)current, sizeof(saved));
        toggle(first, true, true, true);
        assert(*slot == current && !memcmp(saved, (const void *)(uintptr_t)*slot, sizeof(saved)));
        toggle(removed, false, removed != SETTINGS_THEME, removed != SETTINGS_POWER);
        toggle(removed, false, removed != SETTINGS_THEME, removed != SETTINGS_POWER);
        SettingsItem remaining = removed == SETTINGS_THEME ? SETTINGS_POWER : SETTINGS_THEME;
        toggle(remaining, false, false, false);
        toggle(remaining, false, false, false);
    }
}

static void eject_menu(void) {
    const char *error;
    fixture(0x103b18e0u);
    assert(!settings_menu(owners + SETTINGS_EJECT, SETTINGS_EJECT, true, eject_action, &error));
    assert(error && *slot == ORIGINAL);
    fixture(0x1042aee0u);
    uint32_t *caption = (uint32_t *)STRINGS + 1 + 0x43;
    *caption = 0;
    assert(!settings_menu(owners + SETTINGS_EJECT, SETTINGS_EJECT, true, eject_action, &error));
    assert(error && *slot == ORIGINAL && !*caption);
    *caption = captions[0x43];
    toggle(SETTINGS_EJECT, true, false, false);
    uint16_t expected[13] = {0};
    text(expected, "Eject USB");
    assert(!memcmp(owners[SETTINGS_EJECT].caption, expected, sizeof(expected)));
    toggle(SETTINGS_THEME, true, true, false);
    toggle(SETTINGS_POWER, true, true, true);
    toggle(SETTINGS_EJECT, true, true, true);
    toggle(SETTINGS_THEME, false, false, true);
    toggle(SETTINGS_THEME, true, true, true);
    toggle(SETTINGS_POWER, false, true, false);
    toggle(SETTINGS_POWER, true, true, true);
    toggle(SETTINGS_EJECT, false, true, true);
    toggle(SETTINGS_EJECT, true, true, true);
    toggle(SETTINGS_POWER, false, true, false);
    toggle(SETTINGS_THEME, false, false, false);
    toggle(SETTINGS_EJECT, false, false, false);
}

static void launcher_menu(void) {
    const char *error;
    fixture(0x103b1f80u);
    assert(!settings_menu(owners + SETTINGS_LAUNCHER, SETTINGS_LAUNCHER, true, launcher_action, &error));
    assert(error && *slot == ORIGINAL);
    const uint16_t expected[][13] = {
        {'Q','u','i','c','k',' ','l','a','u','n','c','h',0},
        {0x5feb,0x6377,0x542f,0x52a8,0x5668,0},
        {'L','a','n','c','e','u','r',0}
    };
    for (unsigned i = 0; i < 3; ++i) {
        fixture(i ? 0x1042aee0u : 0x10429ec0u);
        language = (UiLanguage)i;
        toggle(SETTINGS_THEME, true, true, false);
        toggle(SETTINGS_EJECT, true, true, false);
        toggle(SETTINGS_POWER, true, true, true);
        uint32_t *caption = (uint32_t *)STRINGS + 1 + 0x42, current = *slot;
        *caption = 0;
        assert(!settings_menu(owners + SETTINGS_LAUNCHER, SETTINGS_LAUNCHER, true, launcher_action, &error));
        assert(error && *slot == current && !*caption);
        *caption = captions[0x42];
        toggle(SETTINGS_LAUNCHER, true, true, true);
        assert(!memcmp(owners[SETTINGS_LAUNCHER].caption, expected[i], sizeof(expected[i])));
        toggle(SETTINGS_POWER, false, true, false);
        toggle(SETTINGS_POWER, true, true, true);
        toggle(SETTINGS_LAUNCHER, false, true, true);
        toggle(SETTINGS_EJECT, false, true, true);
        toggle(SETTINGS_THEME, false, false, true);
        toggle(SETTINGS_POWER, false, false, false);
        toggle(SETTINGS_LAUNCHER, true, false, false);
        toggle(SETTINGS_POWER, true, false, true);
        toggle(SETTINGS_EJECT, true, false, true);
        toggle(SETTINGS_THEME, true, true, true);
        toggle(SETTINGS_POWER, false, true, false);
        toggle(SETTINGS_THEME, false, false, false);
        toggle(SETTINGS_EJECT, false, false, false);
        toggle(SETTINGS_LAUNCHER, false, false, false);
    }
}

static void caption_changes(void) {
    fixture(0x10429ec0u);
    toggle(SETTINGS_THEME, true, true, false);
    uint32_t *caption = (uint32_t *)STRINGS + 1 + 0x41;
    uint32_t original = *caption;
    *caption = 0;
    const char *error = NULL;
    uint32_t current = *slot;
    assert(!settings_menu(owners + SETTINGS_POWER, SETTINGS_POWER, true, power_action, &error));
    assert(error && *slot == current && !owners[SETTINGS_POWER].enabled && !*caption);
    *caption = original;
    toggle(SETTINGS_POWER, true, true, true);
    uint32_t borrowed = *caption;
    *caption = original;
    error = NULL;
    assert(!settings_menu(owners + SETTINGS_POWER, SETTINGS_POWER, false, power_action, &error));
    assert(error && owners[SETTINGS_POWER].enabled && *caption == original);
    *caption = borrowed;
    toggle(SETTINGS_THEME, false, false, true);
    toggle(SETTINGS_POWER, false, false, false);
    for (unsigned i = 0; i < 3; ++i) {
        fixture(0x10429ec0u);
        language = (UiLanguage)i;
        toggle(SETTINGS_POWER, true, false, true);
        toggle(SETTINGS_THEME, true, true, true);
        toggle(SETTINGS_POWER, false, true, false);
        toggle(SETTINGS_THEME, false, false, false);
    }
}

static void foreign_table(void) {
    fixture(0x10429ec0u);
    toggle(SETTINGS_THEME, true, true, false);
    toggle(SETTINGS_POWER, true, true, true);
    uint32_t *foreign = (uint32_t *)0x12100000u;
    const unsigned changed[] = {10, 49, 50, 52, 59};
    for (unsigned change = 0; change < sizeof(changed) / sizeof(*changed); ++change) {
        memcpy(foreign, owners[SETTINGS_POWER].menu, 64 * 4);
        foreign[changed[change]] ^= 1;
        *slot = (uint32_t)(uintptr_t)foreign;
        uint32_t saved[64];
        memcpy(saved, foreign, sizeof(saved));
        uint32_t caption = *owners[SETTINGS_THEME].caption_slot;
        for (unsigned item = 0; item < 2; ++item) {
            for (unsigned enable = 0; enable < 2; ++enable) {
                const char *error = NULL;
                assert(!settings_menu(owners + item, (SettingsItem)item, enable, actions[item], &error));
                assert(error && *error);
                assert(*slot == (uint32_t)(uintptr_t)foreign);
                assert(!memcmp(saved, foreign, sizeof(saved)));
                assert(*owners[SETTINGS_THEME].caption_slot == caption);
                assert(owners[item].enabled && irq == 0x40);
            }
        }
    }
    *slot = 0x14000000u;
    const char *error = NULL;
    assert(!settings_menu(owners, SETTINGS_THEME, false, theme_action, &error));
    assert(error && *slot == 0x14000000u && irq == 0x40);
    *slot = (uint32_t)(uintptr_t)owners[SETTINGS_POWER].menu;
    toggle(SETTINGS_THEME, false, false, true);
    toggle(SETTINGS_POWER, false, false, false);

    fixture(0x10429ec0u);
    memcpy(foreign, native, sizeof(native));
    foreign[0] ^= 1;
    *slot = (uint32_t)(uintptr_t)foreign;
    error = NULL;
    assert(!settings_menu(owners, SETTINGS_THEME, true, theme_action, &error));
    assert(error && !owners[0].enabled && !owners[0].slot);
    assert(*slot == (uint32_t)(uintptr_t)foreign);
}

int main(void) {
#ifdef _WIN32
    void *ram = VirtualAlloc((void *)0x10000000u, 0x04000000u,
                            MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
#else
    void *ram = mmap((void *)0x10000000u, 0x04000000u, PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
#endif
    assert(ram == (void *)0x10000000u);
    const uint32_t markers[] = {0x103b18e0u, 0x103b1f80u, 0x10429ec0u, 0x1042aee0u};
    for (unsigned i = 0; i < sizeof(markers) / sizeof(*markers); ++i)
        for (unsigned first = 0; first < 2; ++first)
            for (unsigned removed = 0; removed < 2; ++removed)
                orders(markers[i], (SettingsItem)first, (SettingsItem)removed);
    foreign_table();
    caption_changes();
    eject_menu();
    launcher_menu();
#ifdef _WIN32
    assert(VirtualFree(ram, 0, MEM_RELEASE));
#else
    assert(!munmap(ram, 0x04000000u));
#endif
    puts("settings menu tests passed");
    return 0;
}
