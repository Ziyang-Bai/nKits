#ifndef NUSB_BROWSER_H
#define NUSB_BROWSER_H

#include "storage.h"
#include <stddef.h>

#define BROWSER_ROWS 9
#define BROWSER_PATH_MAX 4096

typedef enum {
    BROWSER_UNSORTED, BROWSER_NAME_ASC, BROWSER_NAME_DESC,
    BROWSER_SIZE_ASC, BROWSER_SIZE_DESC, BROWSER_MTIME_ASC, BROWSER_MTIME_DESC
} BrowserSort;

/* Owns the names until cleared, independently of the current page. */
typedef struct {
    char **names;
    size_t count, capacity;
} BrowserMarks;

typedef struct {
    char path[BROWSER_PATH_MAX];
    StorageKind kind;
    bool directories_only;
    char filter[768];
    BrowserSort sort;
    BrowserMarks marks;
    struct BrowserRow **rows;
    size_t total;
    FsEntry entries[BROWSER_ROWS + 1];
    uint32_t page;
    unsigned count;
    unsigned selected;
    bool has_next;
} Browser;

void browser_init(Browser *browser);
/* Release the listing and marks on directory/media changes and on exit. */
void browser_clear(Browser *browser);
void browser_storage(Browser *browser, StorageKind kind);
void browser_location(const Browser *browser, StorageLocation *location);
FsResult browser_selection(const Browser *browser, StorageLocation *location);
FsResult browser_load(Browser *browser, uint32_t page);
FsResult browser_search(Browser *browser, const char *filter);
FsResult browser_sort(Browser *browser, BrowserSort sort);
FsResult browser_toggle(Browser *browser);
FsResult browser_select_all(Browser *browser, bool invert);
bool browser_marked(const Browser *browser, unsigned row);
void browser_marks_clear(BrowserMarks *marks);
FsResult browser_move(Browser *browser, int direction, bool whole_page);
FsResult browser_enter(Browser *browser);
FsResult browser_parent(Browser *browser);
bool browser_is_root(const Browser *browser);

#endif
