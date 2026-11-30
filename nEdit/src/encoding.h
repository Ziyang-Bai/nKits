#ifndef NEDIT_ENCODING_H
#define NEDIT_ENCODING_H

#include <stddef.h>
#include <stdint.h>

typedef enum {
    TEXT_ENCODING_AUTO,
    TEXT_ENCODING_UTF8,
    TEXT_ENCODING_UTF8_BOM,
    TEXT_ENCODING_UTF16LE,
    TEXT_ENCODING_UTF16BE,
    TEXT_ENCODING_GBK,
    TEXT_ENCODING_GB18030
} TextEncoding;

const char *text_encoding_name(TextEncoding encoding);
TextEncoding text_encoding_detect(const uint8_t *data, size_t length, size_t *bom);
/* A positive byte count, zero for incomplete input, or -1 for malformed input. */
int text_encoding_decode(TextEncoding encoding, const uint8_t *data, size_t length,
                         uint32_t *value);
/* Returns zero when the scalar cannot be represented. BOMs are handled by the caller. */
size_t text_encoding_encode(TextEncoding encoding, uint32_t value, uint8_t data[4]);

#endif
