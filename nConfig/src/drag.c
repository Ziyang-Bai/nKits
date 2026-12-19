#include "drag.h"
#include "settings.h"
#include "common/resident.h"

#define DRAG_KEY "click_drag"

/* CX II / CX II CAS 6.4.0.74 share the touch interrupt handler. Only the
   held-key branch enters the direction reclassification block at 1001d3e8. */
static const struct {
    volatile uint32_t *word;
    uint32_t original, drag;
} changes[] = {
    /* Keep the original key through release. Only Click (8) tracks motion. */
    {(void *)0x1001cb78, 0xe597c564, 0xe597c548}, /* ldr ip, [r7, #key] */
    {(void *)0x1001cb7c, 0xe35c0000, 0xe35c0008}, /* cmp ip, #8 */
    {(void *)0x1001cb80, 0x1a000218, 0x0a000218}, /* beq 1001d3e8 */
    /* Identical samples stay clicks. For motion, clear key suppression,
       credit the motion threshold and resume native delta/acceleration. */
    {(void *)0x1001d3e8, 0xe2870e56, 0xe59430b8}, /* ldr r3, [r4, #current_xy] */
    {(void *)0x1001d3ec, 0xeb000088, 0xe59420bc}, /* ldr r2, [r4, #previous_xy] */
    {(void *)0x1001d3f0, 0xe3a010ff, 0xe1530002}, /* cmp r3, r2 */
    {(void *)0x1001d3f4, 0xe5871548, 0x0affff8c}, /* beq 1001d22c */
    {(void *)0x1001d3f8, 0xe5973560, 0xe1a03007}, /* mov r3, r7 */
    {(void *)0x1001d3fc, 0xe3530008, 0xe3a00000}, /* mov r0, #0 */
    {(void *)0x1001d400, 0x13a03000, 0xe1c403b0}, /* strh r0, [r4, #0x30] */
    {(void *)0x1001d404, 0x15873564, 0xe1c4c2bc}, /* strh ip, [r4, #0x2c] */
    {(void *)0x1001d408, 0xeaffff5b, 0xeafffdf8}  /* b 1001cbf0 */
};

static bool active;

static bool apply(bool enabled, const char **error) {
    uint32_t marker = *(volatile uint32_t *)0x10000020;
    if (marker != 0x1042aee0 && marker != 0x10429ec0) {
        *error = "Click drag unsupported";
        return false;
    }
    unsigned mask = resident_lock();
    bool installed = *changes[0].word == changes[0].drag;
    for (unsigned i = 0; i < sizeof(changes) / sizeof(changes[0]); ++i) {
        if (*changes[i].word != (installed ? changes[i].drag : changes[i].original)) {
            resident_unlock(mask);
            *error = "Click drag unsupported";
            return false;
        }
    }
    if (enabled != installed) {
        for (unsigned i = 0; i < sizeof(changes) / sizeof(changes[0]); ++i)
            *changes[i].word = enabled ? changes[i].drag : changes[i].original;
        clear_cache();
    }
    resident_unlock(mask);
    active = enabled;
    return true;
}

bool drag_init(const char **error) {
    bool enabled = false;
    *error = NULL;
    if (!settings_flag(DRAG_KEY, &enabled, false, error)) return false;
    return !enabled || apply(true, error);
}

bool drag_enabled(void) {
    return active;
}

bool drag_set_enabled(bool enabled, const char **error) {
    bool previous = active;
    *error = NULL;
    if (!apply(enabled, error)) return false;
    if (settings_flag(DRAG_KEY, &enabled, true, error)) return true;
    apply(previous, error);
    return false;
}
