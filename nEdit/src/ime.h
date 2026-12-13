#ifndef NEDIT_IME_H
#define NEDIT_IME_H

#include "input.h"
#include "../../common/language.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define NEDIT_IME_ABI 0x4e494d31u
#define NEDIT_IME_CANDIDATES 5u

typedef struct {
    const char *preedit;
    const char *candidates[NEDIT_IME_CANDIDATES];
    unsigned count, selected;
    size_t page, total;
} ImeView;

typedef struct {
    uint32_t abi;
    size_t size;
    void *context;
    InputEvent (*read)(void *context);
    bool (*commit)(void *context, const char *text, size_t length);
    bool (*forward)(void *context, InputEvent event);
    void (*draw)(void *context, const ImeView *view);
} ImeHost;

/* The module returns 1 on Flag, 0 when the document closes, or -1 on failure. */
int ime_run(const char *directory, ImeHost *host);
bool ime_available(const char *directory);
bool ime_send(const char *directory, char *text, size_t length, UiLanguage language);

#endif
