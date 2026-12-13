#ifndef NEDIT_UTF8_H
#define NEDIT_UTF8_H

#include <stddef.h>
#include <stdint.h>

static inline int decode_utf8(const uint8_t *data, size_t length, uint32_t *value) {
    uint32_t cp;
    uint32_t minimum;
    unsigned count;
    unsigned index;
    if (data[0] < 0x80) {
        *value = data[0];
        return 1;
    }
    if (data[0] >= 0xc2 && data[0] <= 0xdf) {
        count = 2;
        cp = data[0] & 0x1f;
        minimum = 0x80;
    } else if (data[0] >= 0xe0 && data[0] <= 0xef) {
        count = 3;
        cp = data[0] & 0x0f;
        minimum = 0x800;
    } else if (data[0] >= 0xf0 && data[0] <= 0xf4) {
        count = 4;
        cp = data[0] & 7;
        minimum = 0x10000;
    } else {
        return -1;
    }
    for (index = 1; index < count; ++index) {
        if (index >= length) return 0;
        if ((data[index] & 0xc0) != 0x80) return -1;
        cp = (cp << 6) | (data[index] & 0x3f);
    }
    if (cp < minimum || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) return -1;
    *value = cp;
    return (int)count;
}

#endif
