#ifndef NEDIT_PINYIN_SYSTEM_PLATFORM_H
#define NEDIT_PINYIN_SYSTEM_PLATFORM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct ImeNative;

typedef struct {
    void *root, *focus, *editor;
    unsigned epoch;
} ImeTarget;

/* LOST also covers an uncertain edit: discard composition rather than retry. */
typedef enum {
    IME_SUBMIT_FAILED,
    IME_SUBMIT_OK,
    IME_SUBMIT_LOST
} ImeSubmitResult;

typedef struct {
    void *context;
    void (*lost)(void *);
    void *watched;
    unsigned epoch;
    bool opened, ready;
    unsigned hooks;
    const struct ImeNative *native;
    void *(*get_root)(void);
    void *(*get_focus)(void);
    int (*dispatch)(void *, void *);
    int (*handle_event)(void *, void *);
    void (*rollback)(void *);
    void (*copied)(void *, const char *, size_t);
    int (*add)(const char *, size_t, const uint16_t *);
    uint32_t copy_trampoline[4], copy_entry;
    uint32_t event_trampoline[4], rollback_trampoline[4];
    uint32_t event_entry, rollback_entry, glyph_entry;
    bool active, reached, handled, rejected, ambiguous;
    unsigned depth;
    void *expected_editor, *expected_event;
} ImePlatform;

/* Zero-initialize in resident state; resident_install must succeed first.
   The first image owns the hooks and memory-only loss callback for their life. */
bool ime_platform_open(ImePlatform *platform, void *context,
                       void (*lost)(void *), const char **error);
bool ime_platform_glyphs(ImePlatform *platform, bool enabled);
bool ime_platform_clipboard(ImePlatform *platform, bool enabled);
bool ime_platform_send(ImePlatform *platform, const char *text, size_t length);
void ime_platform_clear(ImePlatform *platform, const char *text, size_t length);
bool ime_platform_target(ImePlatform *platform, ImeTarget *target);
bool ime_platform_status(const ImePlatform *platform, unsigned *x, unsigned *y);
bool ime_platform_chinese(const ImePlatform *platform);
void ime_platform_watch(ImePlatform *platform, const ImeTarget *target);
ImeSubmitResult ime_platform_submit(ImePlatform *platform, const ImeTarget *target,
                                    const uint16_t *text);

#endif
