#include "text.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        exit(1); \
    } \
} while (0)

static void test_next(void) {
    static const struct {
        const char *text;
        uint32_t scalar;
    } valid[] = {
        {"", 0}, {"A", 'A'}, {"\x7f", 0x7f},
        {"\xc2\x80", 0x80}, {"\xdf\xbf", 0x7ff},
        {"\xe0\xa0\x80", 0x800}, {"\xed\x9f\xbf", 0xd7ff},
        {"\xee\x80\x80", 0xe000}, {"\xef\xbf\xbd", 0xfffd},
        {"\xef\xbf\xbf", 0xffff}, {"\xf0\x90\x80\x80", 0x10000},
        {"\xf0\x9f\x98\x80", 0x1f600}, {"\xf4\x8f\xbf\xbf", 0x10ffff}
    };
    static const char *invalid[] = {
        "\x80", "\xbf", "\xc0\xaf", "\xc1\xbf", "\xc2", "\xc2x",
        "\xe0\x80\xaf", "\xe2", "\xe2\x82", "\xe2\x82x",
        "\xed\xa0\x80", "\xed\xbf\xbf", "\xf0\x80\x80\xaf",
        "\xf0", "\xf0\x9f", "\xf0\x9f\x98", "\xf0\x9f\x98x",
        "\xf4\x90\x80\x80", "\xf5\x80\x80\x80", "\xfe", "\xff"
    };
    uint32_t scalar;
    size_t i;
    for (i = 0; i < sizeof(valid) / sizeof(valid[0]); ++i) {
        CHECK(text_next(valid[i].text, &scalar) == strlen(valid[i].text));
        CHECK(scalar == valid[i].scalar);
    }
    for (i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
        CHECK(text_next(invalid[i], &scalar) == 1);
        CHECK(scalar == 0xfffd);
    }
}

static void test_put_utf16(void) {
    static const struct {
        uint32_t scalar;
        uint16_t first, second;
        size_t count;
    } cases[] = {
        {0, 0, 0, 1}, {0x7f, 0x7f, 0, 1},
        {0x8d44, 0x8d44, 0, 1}, {0xffff, 0xffff, 0, 1},
        {0x10000, 0xd800, 0xdc00, 2}, {0x1f600, 0xd83d, 0xde00, 2},
        {0x10ffff, 0xdbff, 0xdfff, 2}
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); ++i) {
        uint16_t out[3] = {0x1234, 0x1234, 0x1234};
        CHECK(text_put_utf16(cases[i].scalar, out) == cases[i].count);
        CHECK(out[0] == cases[i].first);
        if (cases[i].count == 2) CHECK(out[1] == cases[i].second);
        CHECK(out[cases[i].count] == 0x1234);
    }
}

int main(void) {
    test_next();
    test_put_utf16();
    puts("text tests passed");
    return 0;
}
