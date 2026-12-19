#ifndef NKITS_RESIDENT_H
#define NKITS_RESIDENT_H

#define RESIDENT_ABI 14
#ifndef __ASSEMBLER__

#include <libndls.h>
#include <stddef.h>
#include <stdint.h>

/* Refresh callbacks paint the logical RGB565 display target and return whether
   event-thread work is pending. Only event callbacks may call native I/O. */
typedef bool (*ResidentTick)(void *state);
typedef void (*ResidentEvent)(void *state, struct s_ns_event *event);

typedef enum {
    RESIDENT_EXPLORE_DOCUMENTS,
    RESIDENT_EXPLORE_ROOT,
    RESIDENT_EXPLORE_DENY
} ResidentExplore;
typedef ResidentExplore (*ResidentExplorer)(void *state);

#define RESIDENT_SLOTS 18u

typedef struct {
    uint32_t id;
    size_t size;
    const char *build;
    bool tick, event, explorer;
} ResidentInfo;

/* Installed modules in load order. Size counts registered state, not code or heap. */
unsigned resident_list(ResidentInfo modules[RESIDENT_SLOTS], const char **error);

void *resident_install(uint32_t id, const char *build, void *state, size_t size,
                       ResidentTick tick, ResidentEvent event,
                       bool *fresh, const char **error);
/* An absent instance returns NULL without installing hooks or allocating state. */
void *resident_find(uint32_t id, const char *build, size_t size, const char **error);
/* Explorer policies run before the native opener; denial takes precedence. */
bool resident_explorer(uint32_t id, ResidentExplorer policy, const char **error);
bool resident_documents_allowed(void);
/* Matrix keys use the keyboard model captured at installation. */
bool resident_key_down(const t_key *key);
/* Logical RGB565 drawing target during OS callbacks. Buffered displays present
   this target on their next display refresh. */
volatile uint16_t *resident_framebuffer(void);
/* Copy the OS page in logical 320x240 RGB565 order; buffered displays use
   their drawing canvas so LCD transition frames stay out of the copy. */
bool resident_copy_screen(uint16_t pixels[320 * 240]);
/* Present a logical RGB565 canvas immediately from an event callback. */
bool resident_present_screen(const uint16_t pixels[320 * 240]);
uint32_t resident_seconds(void);
/* Short memory-only critical sections shared with the OS timer callback. */
unsigned resident_lock(void);
void resident_unlock(unsigned mask);
/* Publish an ARM jump only if both original words still match. */
int resident_publish(volatile uint32_t *entry, uint32_t *target, uint32_t first, uint32_t second);
/* Direct OS entries for callbacks; extension syscalls remain SDK-only. */
void *resident_native(unsigned syscall);
typedef int (*ResidentLoader)(const char *program, int argc, char **argv);
ResidentLoader resident_document_loader(void);
/* Enter/Esc presses consumed by the chooser can leave releases for its caller. */
int resident_save_dialog(char folder[256], char name[256], unsigned *pending_actions);
/* Button IDs are 1/2; Escape returns 0, independently of button order. */
int resident_question(const uint16_t *title, const uint16_t *text,
                       const uint16_t *first, const uint16_t *second,
                       unsigned *pending_actions);
/* Captured OS entry points, safe from resident event callbacks. */
int resident_open(const char *path, int flags, int mode);
int resident_read(int fd, void *data, unsigned size);
int resident_write(int fd, const void *data, unsigned size);
int resident_close(int fd);
int resident_remove(const char *path);
/* REL rename preserves an existing destination and reports EEXIST. */
int resident_rename(const char *from, const char *to);

int resident_errno(void);
#endif
#endif
