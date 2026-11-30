#include "encoding.h"

#include "../encoding/gb18030.inc"

const char *text_encoding_name(TextEncoding encoding) {
    switch (encoding) {
        case TEXT_ENCODING_AUTO: return "Auto (BOM)";
        case TEXT_ENCODING_UTF8: return "UTF-8";
        case TEXT_ENCODING_UTF8_BOM: return "UTF-8 BOM";
        case TEXT_ENCODING_UTF16LE: return "UTF-16LE";
        case TEXT_ENCODING_UTF16BE: return "UTF-16BE";
        case TEXT_ENCODING_GBK: return "GBK";
        case TEXT_ENCODING_GB18030: return "GB18030";
        default: return "Unknown";
    }
}

TextEncoding text_encoding_detect(const uint8_t *data, size_t length, size_t *bom) {
    *bom = 0;
    if (length >= 3 && data[0] == 0xef && data[1] == 0xbb && data[2] == 0xbf) {
        *bom = 3;
        return TEXT_ENCODING_UTF8_BOM;
    }
    if (length >= 2 && data[0] == 0xff && data[1] == 0xfe) {
        *bom = 2;
        return TEXT_ENCODING_UTF16LE;
    }
    if (length >= 2 && data[0] == 0xfe && data[1] == 0xff) {
        *bom = 2;
        return TEXT_ENCODING_UTF16BE;
    }
    return TEXT_ENCODING_UTF8;
}

static int decode_utf8(const uint8_t *data, size_t length, uint32_t *value) {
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

static uint16_t read_utf16(const uint8_t *data, TextEncoding encoding) {
    if (encoding == TEXT_ENCODING_UTF16LE)
        return (uint16_t)(data[0] | ((uint16_t)data[1] << 8));
    return (uint16_t)(((uint16_t)data[0] << 8) | data[1]);
}

static uint32_t decode_range(uint32_t pointer) {
    size_t low = 0;
    size_t high = GB18030_RANGE_COUNT;
    if ((pointer > 39419 && pointer < 189000) || pointer > 1237575) return 0;
    if (pointer == 7457) return 0xe7c7;
    while (low + 1 < high) {
        size_t middle = low + (high - low) / 2;
        if (gb18030_ranges[middle].pointer <= pointer) low = middle;
        else high = middle;
    }
    return gb18030_ranges[low].codepoint + pointer - gb18030_ranges[low].pointer;
}

int text_encoding_decode(TextEncoding encoding, const uint8_t *data, size_t length,
                         uint32_t *value) {
    uint32_t cp;
    uint32_t pointer;
    if (!length) return 0;
    if (encoding == TEXT_ENCODING_UTF8 || encoding == TEXT_ENCODING_UTF8_BOM)
        return decode_utf8(data, length, value);
    if (encoding == TEXT_ENCODING_UTF16LE || encoding == TEXT_ENCODING_UTF16BE) {
        uint16_t first;
        uint16_t second;
        if (length < 2) return 0;
        first = read_utf16(data, encoding);
        if (first >= 0xdc00 && first <= 0xdfff) return -1;
        if (first < 0xd800 || first > 0xdbff) {
            *value = first;
            return 2;
        }
        if (length < 4) return 0;
        second = read_utf16(data + 2, encoding);
        if (second < 0xdc00 || second > 0xdfff) return -1;
        *value = 0x10000u + (((uint32_t)first - 0xd800u) << 10) + second - 0xdc00u;
        return 4;
    }
    if (encoding != TEXT_ENCODING_GBK && encoding != TEXT_ENCODING_GB18030) return -1;
    if (data[0] <= 0x80) {
        *value = data[0] == 0x80 ? 0x20ac : data[0];
        return 1;
    }
    if (data[0] < 0x81 || data[0] > 0xfe) return -1;
    if (length < 2) return 0;
    if (data[1] >= 0x30 && data[1] <= 0x39 && encoding == TEXT_ENCODING_GB18030) {
        if (length < 3) return 0;
        if (data[2] < 0x81 || data[2] > 0xfe) return -1;
        if (length < 4) return 0;
        if (data[3] < 0x30 || data[3] > 0x39) return -1;
        pointer = (((uint32_t)data[0] - 0x81) * 10 + data[1] - 0x30) * 1260 +
                  ((uint32_t)data[2] - 0x81) * 10 + data[3] - 0x30;
        cp = decode_range(pointer);
        if (!cp) return -1;
        *value = cp;
        return 4;
    }
    if (data[1] < 0x40 || data[1] == 0x7f || data[1] > 0xfe) return -1;
    pointer = ((uint32_t)data[0] - 0x81) * 190 + data[1] -
              (data[1] < 0x7f ? 0x40 : 0x41);
    cp = encoding == TEXT_ENCODING_GBK ? gbk_table[pointer] : gb18030_table[pointer];
    if (!cp) return -1;
    *value = cp;
    return 2;
}

static size_t encode_utf8(uint32_t value, uint8_t data[4]) {
    if (value < 0x80) {
        data[0] = (uint8_t)value;
        return 1;
    }
    if (value < 0x800) {
        data[0] = (uint8_t)(0xc0 | (value >> 6));
        data[1] = (uint8_t)(0x80 | (value & 0x3f));
        return 2;
    }
    if (value < 0x10000) {
        data[0] = (uint8_t)(0xe0 | (value >> 12));
        data[1] = (uint8_t)(0x80 | ((value >> 6) & 0x3f));
        data[2] = (uint8_t)(0x80 | (value & 0x3f));
        return 3;
    }
    data[0] = (uint8_t)(0xf0 | (value >> 18));
    data[1] = (uint8_t)(0x80 | ((value >> 12) & 0x3f));
    data[2] = (uint8_t)(0x80 | ((value >> 6) & 0x3f));
    data[3] = (uint8_t)(0x80 | (value & 0x3f));
    return 4;
}

static void write_utf16(uint16_t value, TextEncoding encoding, uint8_t *data) {
    data[encoding == TEXT_ENCODING_UTF16LE ? 0 : 1] = (uint8_t)value;
    data[encoding == TEXT_ENCODING_UTF16LE ? 1 : 0] = (uint8_t)(value >> 8);
}

size_t text_encoding_encode(TextEncoding encoding, uint32_t value, uint8_t data[4]) {
    size_t low = 0;
    size_t high = encoding == TEXT_ENCODING_GBK ? GBK_REVERSE_COUNT : GB18030_REVERSE_COUNT;
    uint32_t pointer;
    const uint16_t *table = encoding == TEXT_ENCODING_GBK ? gbk_table : gb18030_table;
    const uint16_t *reverse = encoding == TEXT_ENCODING_GBK ? gbk_reverse : gb18030_reverse;
    size_t reverse_count = high;
    if (value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff)) return 0;
    if (encoding == TEXT_ENCODING_UTF8 || encoding == TEXT_ENCODING_UTF8_BOM)
        return encode_utf8(value, data);
    if (encoding == TEXT_ENCODING_UTF16LE || encoding == TEXT_ENCODING_UTF16BE) {
        if (value < 0x10000) {
            write_utf16((uint16_t)value, encoding, data);
            return 2;
        }
        value -= 0x10000;
        write_utf16((uint16_t)(0xd800 | (value >> 10)), encoding, data);
        write_utf16((uint16_t)(0xdc00 | (value & 0x3ff)), encoding, data + 2);
        return 4;
    }
    if (encoding != TEXT_ENCODING_GBK && encoding != TEXT_ENCODING_GB18030) return 0;
    if (value < 0x80 || (encoding == TEXT_ENCODING_GBK && value == 0x20ac)) {
        data[0] = value == 0x20ac ? 0x80 : (uint8_t)value;
        return 1;
    }
    while (low < high) {
        size_t middle = low + (high - low) / 2;
        uint32_t cp = table[reverse[middle]];
        if (cp < value) low = middle + 1;
        else high = middle;
    }
    if (low < reverse_count && table[reverse[low]] == value) {
        pointer = reverse[low];
        data[0] = (uint8_t)(pointer / 190 + 0x81);
        pointer %= 190;
        data[1] = (uint8_t)(pointer + (pointer < 0x3f ? 0x40 : 0x41));
        return 2;
    }
    if (encoding == TEXT_ENCODING_GBK) return 0;
    low = 0;
    high = GB18030_RANGE_COUNT;
    while (low + 1 < high) {
        size_t middle = low + (high - low) / 2;
        if (gb18030_ranges[middle].codepoint <= value) low = middle;
        else high = middle;
    }
    pointer = value == 0xe7c7 ? 7457 :
              gb18030_ranges[low].pointer + value - gb18030_ranges[low].codepoint;
    data[0] = (uint8_t)(pointer / 12600 + 0x81);
    pointer %= 12600;
    data[1] = (uint8_t)(pointer / 1260 + 0x30);
    pointer %= 1260;
    data[2] = (uint8_t)(pointer / 10 + 0x81);
    data[3] = (uint8_t)(pointer % 10 + 0x30);
    return 4;
}
