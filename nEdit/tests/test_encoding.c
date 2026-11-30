#include "text_buffer.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define INPUT_PATH "build/encoding-input.bin"
#define OUTPUT_PATH "build/encoding-output.bin"
#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        return false; \
    } \
} while (0)

/* Disk fixtures are literal bytes, independent of the conversion routines. */
static const uint8_t utf8[] = "A\xe4\xb8\xad\xe6\x96\x87\r\n";
static const uint8_t utf8_bom[] = "\xef\xbb\xbf" "A\xe4\xb8\xad\xe6\x96\x87\r\n";
static const uint8_t utf16le[] = {0xff, 0xfe, 0x41, 0, 0x2d, 0x4e, 0x87, 0x65, 13, 0, 10, 0};
static const uint8_t utf16be[] = {0xfe, 0xff, 0, 0x41, 0x4e, 0x2d, 0x65, 0x87, 0, 13, 0, 10};
static const uint8_t gbk[] = {0x41, 0xd6, 0xd0, 0xce, 0xc4, 13, 10};

static bool write_fixture(const uint8_t *data, size_t length) {
    FILE *file = fopen(INPUT_PATH, "wb");
    CHECK(file != NULL);
    CHECK(fwrite(data, 1, length, file) == length);
    CHECK(fclose(file) == 0);
    return true;
}

static bool expect_file(const char *path, const uint8_t *data, size_t length) {
    size_t index;
    FILE *file = fopen(path, "rb");
    CHECK(file != NULL);
    for (index = 0; index < length; ++index) CHECK(fgetc(file) == data[index]);
    CHECK(fgetc(file) == EOF && !ferror(file));
    CHECK(fclose(file) == 0);
    return true;
}

static bool expect_buffer(const TextBuffer *buffer, const uint8_t *data, size_t length) {
    size_t index;
    uint8_t value;
    CHECK(text_buffer_size(buffer) == length);
    for (index = 0; index < length; ++index) {
        CHECK(text_buffer_get(buffer, index, &value));
        CHECK(value == data[index]);
    }
    return true;
}

static bool roundtrip(TextEncoding encoding, const uint8_t *data, size_t length) {
    TextBuffer buffer;
    uint8_t expected[64];
    size_t suffix = 1;
    bool marked = encoding != TEXT_ENCODING_UTF8 && encoding != TEXT_ENCODING_GBK &&
                  encoding != TEXT_ENCODING_GB18030;
    CHECK(write_fixture(data, length));
    if (marked) CHECK(text_buffer_open(&buffer, INPUT_PATH));
    else CHECK(text_buffer_open_encoding(&buffer, INPUT_PATH, encoding));
    CHECK(text_buffer_encoding(&buffer) == encoding);
    CHECK(!text_buffer_modified(&buffer));
    CHECK(expect_buffer(&buffer, utf8, sizeof(utf8) - 1));
    CHECK(text_buffer_insert(&buffer, text_buffer_size(&buffer), '!'));
    /* Place the gap between the first and second bytes of U+4E2D. */
    CHECK(text_buffer_insert_span(&buffer, 2, NULL, 0));
    memcpy(expected, data, length);
    expected[length] = '!';
    if (encoding == TEXT_ENCODING_UTF16LE) {
        expected[length + 1] = 0;
        suffix = 2;
    } else if (encoding == TEXT_ENCODING_UTF16BE) {
        expected[length] = 0;
        expected[length + 1] = '!';
        suffix = 2;
    }
    CHECK(text_buffer_save_as(&buffer, OUTPUT_PATH));
    CHECK(!text_buffer_modified(&buffer));
    CHECK(!strcmp(text_buffer_path(&buffer), OUTPUT_PATH));
    CHECK(expect_file(INPUT_PATH, data, length));
    CHECK(expect_file(OUTPUT_PATH, expected, length + suffix));
    CHECK(text_buffer_reload(&buffer));
    CHECK(text_buffer_encoding(&buffer) == encoding);
    CHECK(expect_buffer(&buffer, (const uint8_t *)"A\xe4\xb8\xad\xe6\x96\x87\r\n!", sizeof(utf8)));
    CHECK(text_buffer_save(&buffer));
    CHECK(expect_file(OUTPUT_PATH, expected, length + suffix));
    text_buffer_close(&buffer);
    return true;
}

static bool test_roundtrips(void) {
    CHECK(roundtrip(TEXT_ENCODING_UTF8, utf8, sizeof(utf8) - 1));
    CHECK(roundtrip(TEXT_ENCODING_UTF8_BOM, utf8_bom, sizeof(utf8_bom) - 1));
    CHECK(roundtrip(TEXT_ENCODING_UTF16LE, utf16le, sizeof(utf16le)));
    CHECK(roundtrip(TEXT_ENCODING_UTF16BE, utf16be, sizeof(utf16be)));
    CHECK(roundtrip(TEXT_ENCODING_GBK, gbk, sizeof(gbk)));
    CHECK(roundtrip(TEXT_ENCODING_GB18030, gbk, sizeof(gbk)));
    return true;
}

static bool test_raw_and_bom(void) {
    static const uint8_t raw[] = {0xff, 0xc0, 0xaf, '\r', '\n', 0, 0x80};
    TextBuffer buffer;
    CHECK(write_fixture(raw, sizeof(raw)));
    CHECK(text_buffer_open(&buffer, INPUT_PATH));
    CHECK(text_buffer_encoding(&buffer) == TEXT_ENCODING_UTF8);
    CHECK(expect_buffer(&buffer, raw, sizeof(raw)));
    CHECK(text_buffer_save(&buffer));
    CHECK(expect_file(INPUT_PATH, raw, sizeof(raw)));
    CHECK(text_buffer_set_encoding(&buffer, TEXT_ENCODING_UTF16LE));
    CHECK(text_buffer_modified(&buffer));
    CHECK(!text_buffer_save(&buffer));
    CHECK(text_buffer_modified(&buffer));
    CHECK(expect_file(INPUT_PATH, raw, sizeof(raw)));
    text_buffer_close(&buffer);

    CHECK(write_fixture(utf8_bom, 3));
    CHECK(text_buffer_open(&buffer, INPUT_PATH));
    CHECK(text_buffer_encoding(&buffer) == TEXT_ENCODING_UTF8_BOM);
    CHECK(text_buffer_size(&buffer) == 0);
    CHECK(text_buffer_save(&buffer));
    CHECK(expect_file(INPUT_PATH, utf8_bom, 3));
    text_buffer_close(&buffer);

    CHECK(write_fixture(utf16le + 2, sizeof(utf16le) - 2));
    CHECK(text_buffer_open_encoding(&buffer, INPUT_PATH, TEXT_ENCODING_UTF16LE));
    CHECK(!buffer.encoding_bom);
    CHECK(text_buffer_reload(&buffer));
    CHECK(!buffer.encoding_bom);
    CHECK(text_buffer_save(&buffer));
    CHECK(expect_file(INPUT_PATH, utf16le + 2, sizeof(utf16le) - 2));
    text_buffer_close(&buffer);

    CHECK(write_fixture(utf8, sizeof(utf8) - 1));
    CHECK(text_buffer_open_encoding(&buffer, INPUT_PATH, TEXT_ENCODING_UTF8_BOM));
    CHECK(text_buffer_save(&buffer));
    CHECK(expect_file(INPUT_PATH, utf8_bom, sizeof(utf8_bom) - 1));
    text_buffer_close(&buffer);
    return true;
}

static bool test_conversion(void) {
    TextBuffer buffer;
    CHECK(write_fixture(utf8, sizeof(utf8) - 1));
    CHECK(text_buffer_open(&buffer, INPUT_PATH));
    CHECK(!text_buffer_set_encoding(&buffer, TEXT_ENCODING_AUTO));
    CHECK(!text_buffer_modified(&buffer));
    CHECK(text_buffer_set_encoding(&buffer, TEXT_ENCODING_UTF8));
    CHECK(!text_buffer_modified(&buffer));
    CHECK(text_buffer_set_encoding(&buffer, TEXT_ENCODING_UTF16BE));
    CHECK(text_buffer_modified(&buffer));
    CHECK(text_buffer_save(&buffer));
    CHECK(expect_file(INPUT_PATH, utf16be, sizeof(utf16be)));
    CHECK(text_buffer_set_encoding(&buffer, TEXT_ENCODING_GBK));
    CHECK(text_buffer_save(&buffer));
    CHECK(expect_file(INPUT_PATH, gbk, sizeof(gbk)));
    CHECK(text_buffer_set_encoding(&buffer, TEXT_ENCODING_UTF8_BOM));
    CHECK(text_buffer_save(&buffer));
    CHECK(expect_file(INPUT_PATH, utf8_bom, sizeof(utf8_bom) - 1));
    CHECK(text_buffer_set_encoding(&buffer, TEXT_ENCODING_UTF8));
    CHECK(text_buffer_save(&buffer));
    CHECK(expect_file(INPUT_PATH, utf8, sizeof(utf8) - 1));
    text_buffer_close(&buffer);
    return true;
}

static bool test_supplementary(void) {
    static const uint8_t disk[] = {0x95, 0x30, 0x85, 0x32, 0x90, 0x30, 0x81, 0x30,
                                   0xe3, 0x32, 0x9a, 0x35};
    static const uint8_t text[] = "\xf0\x9f\x99\x82\xf0\x90\x80\x80\xf4\x8f\xbf\xbf";
    static const uint8_t surrogates[] = {0xff, 0xfe, 0x3d, 0xd8, 0x42, 0xde,
                                        0, 0xd8, 0, 0xdc, 0xff, 0xdb, 0xff, 0xdf};
    TextBuffer buffer;
    CHECK(write_fixture(disk, sizeof(disk)));
    CHECK(text_buffer_open_encoding(&buffer, INPUT_PATH, TEXT_ENCODING_GB18030));
    CHECK(expect_buffer(&buffer, text, sizeof(text) - 1));
    CHECK(text_buffer_insert_span(&buffer, 1, NULL, 0));
    CHECK(text_buffer_save(&buffer));
    CHECK(expect_file(INPUT_PATH, disk, sizeof(disk)));
    CHECK(text_buffer_set_encoding(&buffer, TEXT_ENCODING_UTF16LE));
    CHECK(text_buffer_save(&buffer));
    CHECK(expect_file(INPUT_PATH, surrogates, sizeof(surrogates)));
    CHECK(text_buffer_reload(&buffer));
    CHECK(expect_buffer(&buffer, text, sizeof(text) - 1));
    text_buffer_close(&buffer);
    return true;
}

static bool failed_reopen(TextEncoding encoding, const uint8_t *data, size_t length) {
    static const uint8_t keep[] = "keep!";
    TextBuffer buffer;
    uint8_t *original;
    size_t capacity;
    size_t start;
    size_t end;
    CHECK(write_fixture(keep, sizeof(keep) - 2));
    CHECK(text_buffer_open(&buffer, INPUT_PATH));
    CHECK(text_buffer_insert(&buffer, text_buffer_size(&buffer), '!'));
    CHECK(text_buffer_insert_span(&buffer, 2, NULL, 0));
    original = buffer.data;
    capacity = buffer.capacity;
    start = buffer.gap_start;
    end = buffer.gap_end;
    CHECK(write_fixture(data, length));
    CHECK(!text_buffer_reload_encoding(&buffer, encoding));
    CHECK(buffer.data == original && buffer.capacity == capacity);
    CHECK(buffer.gap_start == start && buffer.gap_end == end);
    CHECK(text_buffer_encoding(&buffer) == TEXT_ENCODING_UTF8);
    CHECK(text_buffer_modified(&buffer));
    CHECK(expect_buffer(&buffer, keep, sizeof(keep) - 1));
    CHECK(expect_file(INPUT_PATH, data, length));
    CHECK(remove(INPUT_PATH) == 0);
    CHECK(!text_buffer_reload(&buffer));
    CHECK(buffer.data == original);
    CHECK(expect_buffer(&buffer, keep, sizeof(keep) - 1));
    text_buffer_close(&buffer);
    return true;
}

static bool test_malformed(void) {
    static const uint8_t odd[] = {0xff, 0xfe, 0x41};
    static const uint8_t high[] = {0xff, 0xfe, 0, 0xd8};
    static const uint8_t low[] = {0xfe, 0xff, 0xdc, 0};
    static const uint8_t pair[] = {0xfe, 0xff, 0xd8, 0, 0, 0x41};
    static const uint8_t short_pair[] = {0xff, 0xfe, 0, 0xd8, 0};
    static const uint8_t bad_utf8[] = {0xef, 0xbb, 0xbf, 0xed, 0xa0, 0x80};
    static const uint8_t gb_truncated[] = {0x81, 0x30, 0x81};
    static const uint8_t gb_bad[] = {0x81, 0x30, 0x40, 0x30};
    static const uint8_t gb_unused[] = {0x84, 0x32, 0xa5, 0x30};
    static const uint8_t gbk_bad[] = {0x81, 0x7f};
    static const uint8_t gbk_truncated[] = {0x81};
    CHECK(failed_reopen(TEXT_ENCODING_AUTO, odd, sizeof(odd)));
    CHECK(failed_reopen(TEXT_ENCODING_AUTO, high, sizeof(high)));
    CHECK(failed_reopen(TEXT_ENCODING_AUTO, low, sizeof(low)));
    CHECK(failed_reopen(TEXT_ENCODING_AUTO, pair, sizeof(pair)));
    CHECK(failed_reopen(TEXT_ENCODING_AUTO, short_pair, sizeof(short_pair)));
    CHECK(failed_reopen(TEXT_ENCODING_AUTO, bad_utf8, sizeof(bad_utf8)));
    CHECK(failed_reopen(TEXT_ENCODING_GB18030, gb_truncated, sizeof(gb_truncated)));
    CHECK(failed_reopen(TEXT_ENCODING_GB18030, gb_bad, sizeof(gb_bad)));
    CHECK(failed_reopen(TEXT_ENCODING_GB18030, gb_unused, sizeof(gb_unused)));
    CHECK(failed_reopen(TEXT_ENCODING_GBK, gbk_bad, sizeof(gbk_bad)));
    CHECK(failed_reopen(TEXT_ENCODING_GBK, gbk_truncated, sizeof(gbk_truncated)));
    return true;
}

static bool test_save_failure(void) {
    static const uint8_t emoji[] = "\xf0\x9f\x99\x82";
    static const uint8_t keep[] = "destination";
    TextBuffer buffer;
    FILE *file;
    CHECK(write_fixture(emoji, sizeof(emoji) - 1));
    CHECK(text_buffer_open(&buffer, INPUT_PATH));
    file = fopen(OUTPUT_PATH, "wb");
    CHECK(file != NULL);
    CHECK(fwrite(keep, 1, sizeof(keep) - 1, file) == sizeof(keep) - 1);
    CHECK(fclose(file) == 0);
    CHECK(text_buffer_set_encoding(&buffer, TEXT_ENCODING_GBK));
    CHECK(!text_buffer_save_as(&buffer, OUTPUT_PATH));
    CHECK(text_buffer_modified(&buffer));
    CHECK(!strcmp(text_buffer_path(&buffer), INPUT_PATH));
    CHECK(expect_file(OUTPUT_PATH, keep, sizeof(keep) - 1));
    CHECK(expect_buffer(&buffer, emoji, sizeof(emoji) - 1));
    CHECK(!text_buffer_save(&buffer));
    CHECK(expect_file(INPUT_PATH, emoji, sizeof(emoji) - 1));
    CHECK(text_buffer_modified(&buffer));
    CHECK(text_buffer_set_encoding(&buffer, TEXT_ENCODING_GB18030));
    CHECK(text_buffer_save(&buffer));
    CHECK(text_buffer_reload(&buffer));
    CHECK(expect_buffer(&buffer, emoji, sizeof(emoji) - 1));
    text_buffer_close(&buffer);
    return true;
}

static bool test_chunk_boundary(void) {
    static const uint8_t disk[] = {0x95, 0x30, 0x85, 0x32};
    TextBuffer buffer;
    FILE *file = fopen(INPUT_PATH, "wb");
    unsigned index;
    CHECK(file != NULL);
    for (index = 0; index < 4095; ++index) CHECK(fputc('x', file) == 'x');
    CHECK(fwrite(disk, 1, sizeof(disk), file) == sizeof(disk));
    CHECK(fclose(file) == 0);
    CHECK(text_buffer_open_encoding(&buffer, INPUT_PATH, TEXT_ENCODING_GB18030));
    CHECK(text_buffer_size(&buffer) == 4099);
    for (index = 0; index < sizeof(disk); ++index) {
        uint8_t value;
        CHECK(text_buffer_get(&buffer, 4095 + index, &value));
        CHECK(value == ((const uint8_t *)"\xf0\x9f\x99\x82")[index]);
    }
    CHECK(text_buffer_save(&buffer));
    CHECK(text_buffer_reload(&buffer));
    CHECK(text_buffer_size(&buffer) == 4099);
    text_buffer_close(&buffer);
    return true;
}

static bool test_complete_gb18030(void) {
    uint32_t cp;
    for (cp = 0; cp <= 0x10ffff; ++cp) {
        uint8_t data[4];
        uint32_t decoded;
        size_t length;
        if (cp >= 0xd800 && cp <= 0xdfff) continue;
        length = text_encoding_encode(TEXT_ENCODING_GB18030, cp, data);
        CHECK(length != 0);
        CHECK(text_encoding_decode(TEXT_ENCODING_GB18030, data, length, &decoded) == (int)length);
        CHECK(decoded == cp);
    }
    return true;
}

static bool test_mapping_profile(void) {
    static const uint8_t revised[] = {0xa8, 0xbc};
    static const uint8_t pua[] = {0xa3, 0xa0};
    static const uint8_t swapped[] = {0x81, 0x35, 0xf4, 0x37};
    static const uint8_t punctuation[] = {0xa1, 0xa4, 0xa1, 0xaa, 0x80};
    static const uint8_t punctuation_utf8[] = "\xc2\xb7\xe2\x80\x94\xe2\x82\xac";
    uint8_t data[4];
    uint32_t value;
    TextBuffer buffer;
    CHECK(text_encoding_decode(TEXT_ENCODING_GB18030, revised, 2, &value) == 2);
    CHECK(value == 0x1e3f);
    CHECK(text_encoding_decode(TEXT_ENCODING_GBK, revised, 2, &value) == -1);
    CHECK(text_encoding_encode(TEXT_ENCODING_GBK, 0x1e3f, data) == 0);
    CHECK(text_encoding_encode(TEXT_ENCODING_GB18030, 0xe5e5, data) == 2);
    CHECK(!memcmp(data, pua, 2));
    CHECK(text_encoding_encode(TEXT_ENCODING_GB18030, 0xe7c7, data) == 4);
    CHECK(!memcmp(data, swapped, 4));
    CHECK(write_fixture(punctuation, sizeof(punctuation)));
    CHECK(text_buffer_open(&buffer, INPUT_PATH));
    CHECK(text_buffer_encoding(&buffer) == TEXT_ENCODING_UTF8);
    CHECK(expect_buffer(&buffer, punctuation, sizeof(punctuation)));
    CHECK(text_buffer_reload_encoding(&buffer, TEXT_ENCODING_GBK));
    CHECK(expect_buffer(&buffer, punctuation_utf8, sizeof(punctuation_utf8) - 1));
    CHECK(text_buffer_save(&buffer));
    CHECK(expect_file(INPUT_PATH, punctuation, sizeof(punctuation)));
    text_buffer_close(&buffer);
    return true;
}

int main(void) {
    bool ok = test_roundtrips() && test_raw_and_bom() && test_conversion() &&
              test_supplementary() && test_malformed() && test_save_failure() &&
              test_chunk_boundary() && test_mapping_profile() && test_complete_gb18030();
    remove(INPUT_PATH);
    remove(OUTPUT_PATH);
    remove(INPUT_PATH ".nedit.tmp");
    remove(OUTPUT_PATH ".nedit.tmp");
    remove(INPUT_PATH ".nedit.backup");
    remove(OUTPUT_PATH ".nedit.backup");
    if (!ok) return 1;
    puts("encoding tests passed");
    return 0;
}
