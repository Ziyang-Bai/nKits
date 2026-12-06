#ifndef NEDIT_PINYIN_SYSTEM_PLATFORM_H
#define NEDIT_PINYIN_SYSTEM_PLATFORM_H

#include <stdbool.h>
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
    uint32_t event_trampoline[4], rollback_trampoline[4];
    uint32_t event_entry, rollback_entry;
    bool active, reached, handled, rejected, ambiguous;
    unsigned depth;
    void *expected_editor, *expected_event;
} ImePlatform;

/* Zero-initialize in resident state; resident_install must succeed first.
   The first image owns the hooks and memory-only loss callback for their life. */
bool ime_platform_open(ImePlatform *platform, void *context,
                       void (*lost)(void *), const char **error);
bool ime_platform_target(ImePlatform *platform, ImeTarget *target);
void ime_platform_watch(ImePlatform *platform, const ImeTarget *target);
ImeSubmitResult ime_platform_submit(ImePlatform *platform, const ImeTarget *target,
                                    const uint16_t *text);

#endif
