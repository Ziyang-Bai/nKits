#ifndef NEDIT_PINYIN_SYSTEM_H
#define NEDIT_PINYIN_SYSTEM_H

#include "options.h"
#include "../../common/language.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PINYIN_SYSTEM_ABI 0x4e495333u
#define PINYIN_CLIPBOARD_BYTES 768u

typedef enum {
    PINYIN_SYSTEM_QUERY,
    PINYIN_SYSTEM_SUSPEND,
    PINYIN_SYSTEM_RESUME,
    PINYIN_SYSTEM_ENABLE,
    PINYIN_SYSTEM_DISABLE,
    PINYIN_SYSTEM_CONFIGURE,
    PINYIN_SYSTEM_PHRASES,
    PINYIN_SYSTEM_SEND,
    PINYIN_SYSTEM_READ
} PinyinSystemAction;

typedef struct {
    uint32_t abi;
    size_t size;
    PinyinSystemAction action;
    bool installed, enabled;
    PinyinOptions options;
    char *clipboard;
    size_t length;
    UiLanguage language;
    char error[160];
} PinyinSystemRequest;

/* The synchronous caller owns the request, including the returned error text. */
int pinyin_system_request(PinyinSystemRequest *request);
bool pinyin_system_retained(void);
uintptr_t pinyin_system_argument(int argc, char **argv);

#endif
