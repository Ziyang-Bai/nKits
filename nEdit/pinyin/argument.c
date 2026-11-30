#include "engine.h"

#include <string.h>

uintptr_t pinyin_argument(int argc, char **argv) {
    static const char prefix[] = "--nedit-ime=";
    const char *text;
    uintptr_t address = 0;
    size_t digits = 0;
    if (argc != 2 || !argv || !argv[1] ||
        strncmp(argv[1], prefix, sizeof(prefix) - 1)) return 0;
    text = argv[1] + sizeof(prefix) - 1;
    while (*text) {
        unsigned digit;
        if (*text >= '0' && *text <= '9') digit = (unsigned)(*text - '0');
        else if (*text >= 'a' && *text <= 'f') digit = (unsigned)(*text - 'a' + 10);
        else if (*text >= 'A' && *text <= 'F') digit = (unsigned)(*text - 'A' + 10);
        else return 0;
        if (++digits > sizeof(address) * 2 || address > (UINTPTR_MAX - digit) / 16) return 0;
        address = address * 16 + digit;
        ++text;
    }
    if (!digits || !address || address % sizeof(uint32_t)) return 0;
    return address;
}

