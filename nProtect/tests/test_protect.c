#include "protect.h"
#include "browser.h"
#include "config_path.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void combinations(void) {
    ProtectCombo combo;
    assert(protect_parse(&combo, " ctrl + shift + a "));
    assert(combo.count == 3 && combo.keys[0] == PROTECT_KEY_CTRL &&
        combo.keys[1] == PROTECT_KEY_SHIFT && combo.keys[2] == PROTECT_KEY_A);
    ProtectCombo before = combo;
    static const char *const bad[] = {"", " ", "+A", "A+", "A++B", "A+A", "A+a", "CTRL+SHIFT+A+B+C", "HOME", "ENTER", "A B", "ABCDEFGHIJKLMNOP", "A\n"};
    for (unsigned i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i) {
        assert(!protect_parse(&combo, bad[i]));
        assert(!memcmp(&combo, &before, sizeof(combo)));
    }
    assert(protect_parse(&combo, "EQU"));
    assert(combo.count == 1 && combo.keys[0] == PROTECT_KEY_EQU);
    assert(protect_parse(&combo, "Z+9+DEL+TAB"));
    assert(combo.count == PROTECT_MAX_KEYS && combo.keys[0] == PROTECT_KEY_Z &&
        combo.keys[1] == PROTECT_KEY_9 && combo.keys[2] == PROTECT_KEY_DEL &&
        combo.keys[3] == PROTECT_KEY_TAB);
}

static void configuration(void) {
    Protect protect, decoded;
    char data[PROTECT_CONFIG_SIZE], text[PROTECT_CONFIG_SIZE];
    protect_defaults(&protect);
    assert(protect_parse(&protect.combo, "CTRL+SHIFT+A"));
    protect.enabled = false;
    size_t size = protect_encode(&protect, data);
    protect_defaults(&decoded);
    assert(protect_decode(&decoded, data, size));
    assert(!decoded.enabled);
    protect_format(&decoded.combo, text);
    assert(!strcmp(text, "CTRL+SHIFT+A"));
    Protect before = decoded;
    for (size_t i = 0; i < size; ++i) {
        assert(!protect_decode(&decoded, data, i));
        assert(!memcmp(&decoded, &before, sizeof(decoded)));
    }
    static const char *const bad[] = {
        "nProtect2\n1\n=\n", "nProtect1\n2\n=\n", "nProtect1\n1\n\n",
        "nProtect1\n1\nA+A\n", "nProtect1\n1\n=\nextra", "nProtect1\n1\n=\n\n"
    };
    for (unsigned i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i) {
        assert(!protect_decode(&decoded, bad[i], strlen(bad[i])));
        assert(!memcmp(&decoded, &before, sizeof(decoded)));
    }
    data[12] = 0;
    assert(!protect_decode(&decoded, data, size));
    memset(data, 'A', sizeof(data));
    assert(!protect_decode(&decoded, data, sizeof(data)));
}

static void migration(void) {
    char root[] = "/tmp/nprotect-config-XXXXXX";
    char legacy[512], path[512], directory[512], data[PROTECT_CONFIG_SIZE];
    Protect protect, decoded;
    assert(mkdtemp(root));
    protect_defaults(&protect);
    assert(protect_parse(&protect.combo, "CTRL+SHIFT+A"));
    protect.enabled = false;
    size_t size = protect_encode(&protect, data);
    assert(browser_join_path(legacy, sizeof(legacy), root, "nprotect.cfg"));
    FILE *file = fopen(legacy, "wb");
    assert(file && fwrite(data, 1, size, file) == size);
    assert(!fclose(file));
    assert(config_path(path, sizeof(path), root, "nprotect.cfg", legacy));
    assert(access(legacy, F_OK) == -1);
    file = fopen(path, "rb");
    assert(file && fread(data, 1, sizeof(data), file) == size);
    assert(!ferror(file) && !fclose(file));
    assert(protect_decode(&decoded, data, size));
    assert(!decoded.enabled && decoded.combo.count == 3 &&
        decoded.combo.keys[0] == PROTECT_KEY_CTRL &&
        decoded.combo.keys[1] == PROTECT_KEY_SHIFT &&
        decoded.combo.keys[2] == PROTECT_KEY_A);
    assert(!remove(path));
    assert(browser_join_path(directory, sizeof(directory), root, "ndless/nkits"));
    assert(!rmdir(directory));
    assert(browser_join_path(directory, sizeof(directory), root, "ndless"));
    assert(!rmdir(directory));
    assert(!rmdir(root));
}

int main(void) {
    combinations();
    configuration();
    migration();
    return 0;
}
