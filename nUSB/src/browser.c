#include "browser.h"
#include "trash.h"

#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* Keep the fixed fields after FsEntry.name, but only the used name bytes. */
typedef struct BrowserRow {
    uint64_t key;
    unsigned char fields[sizeof(FsEntry) - offsetof(FsEntry, size)];
    char name[];
} BrowserRow;

static void *grow(void *items, size_t *capacity, size_t width) {
    size_t next = *capacity ? *capacity * 2 : 16;
    if (next < *capacity || next > SIZE_MAX / width) return NULL;
    items = realloc(items, next * width);
    if (items) *capacity = next;
    return items;
}

void browser_marks_clear(BrowserMarks *marks) {
    size_t i;
    for (i = 0; i < marks->count; ++i) free(marks->names[i]);
    free(marks->names);
    *marks = (BrowserMarks){0};
}

static void clear_rows(Browser *browser) {
    size_t i;
    for (i = 0; i < browser->total; ++i) free(browser->rows[i]);
    free(browser->rows);
    browser->rows = NULL;
    browser->total = 0;
    browser->count = 0;
    browser->selected = 0;
    browser->page = 0;
    browser->has_next = false;
}

void browser_clear(Browser *browser) {
    clear_rows(browser);
    browser_marks_clear(&browser->marks);
    browser->filter[0] = 0;
}

void browser_init(Browser *browser) {
    browser->marks = (BrowserMarks){0};
    browser->rows = NULL;
    browser->total = 0;
    browser->sort = BROWSER_UNSORTED;
    browser->directories_only = false;
    browser_storage(browser, STORAGE_USB);
}

void browser_storage(Browser *browser, StorageKind kind) {
    browser->kind = kind;
    strcpy(browser->path, kind == STORAGE_USB ? "0:/" : "/documents");
    browser_clear(browser);
}

void browser_location(const Browser *browser, StorageLocation *location) {
    location->kind = browser->kind;
    strcpy(location->path, browser->path);
}

FsResult browser_selection(const Browser *browser, StorageLocation *location) {
    StorageLocation parent;
    if (!browser->count) return FS_NOT_FOUND;
    browser_location(browser, &parent);
    return storage_join(location, &parent, browser->entries[browser->selected].name);
}

bool browser_is_root(const Browser *browser) {
    return strcmp(browser->path, browser->kind == STORAGE_USB ? "0:/" : "/documents") == 0;
}

static FsResult next_visible(const Browser *browser, StorageDir *dir, FsEntry *entry, bool *end) {
    size_t length = strlen(browser->filter);
    for (;;) {
        const char *p;
        FsResult result = storage_next(dir, entry, end);
        if (result != FS_OK || *end) return result;
        if (browser->directories_only && !entry->is_directory) continue;
        if (length) {
            for (p = entry->name; *p && strncasecmp(p, browser->filter, length); ++p) {}
            if (!*p) continue;
        }
        if (entry->is_directory && browser_is_root(browser) &&
            !(browser->kind == STORAGE_USB ? strcasecmp(entry->name, TRASH_NAME) :
                                             strcmp(entry->name, TRASH_NAME))) {
            bool owned;
            result = trash_owned(browser->kind, &owned);
            if (result != FS_OK) return result;
            if (owned) continue;
        }
        return FS_OK;
    }
}

static int compare_rows(const void *left, const void *right) {
    const BrowserRow *a = *(BrowserRow *const *)left;
    const BrowserRow *b = *(BrowserRow *const *)right;
    int order;
    if (a->key != b->key) return a->key < b->key ? -1 : 1;
    order = strcasecmp(a->name, b->name);
    return order ? order : strcmp(a->name, b->name);
}

static FsResult index_entry(Browser *browser, const FsEntry *entry, size_t *capacity) {
    size_t length = strlen(entry->name) + 1;
    BrowserRow *row;
    if (browser->total == *capacity) {
        BrowserRow **rows = grow(browser->rows, capacity, sizeof(*rows));
        if (!rows) return FS_NO_MEMORY;
        browser->rows = rows;
    }
    row = malloc(sizeof(*row) + length);
    if (!row) return FS_NO_MEMORY;
    if (browser->sort == BROWSER_SIZE_ASC || browser->sort == BROWSER_SIZE_DESC)
        row->key = entry->size;
    else if (browser->sort == BROWSER_MTIME_ASC || browser->sort == BROWSER_MTIME_DESC)
        row->key = (uint32_t)entry->date << 16 | entry->time;
    else row->key = 0;
    memcpy(row->fields, (const unsigned char *)entry + offsetof(FsEntry, size), sizeof(row->fields));
    memcpy(row->name, entry->name, length);
    browser->rows[browser->total++] = row;
    return FS_OK;
}

static const BrowserRow *sorted_row(const Browser *browser, size_t i) {
    if (browser->sort == BROWSER_NAME_DESC || browser->sort == BROWSER_SIZE_DESC ||
        browser->sort == BROWSER_MTIME_DESC) i = browser->total - 1 - i;
    return browser->rows[i];
}

static void sorted_page(Browser *browser, uint32_t page) {
    uint64_t offset = (uint64_t)page * BROWSER_ROWS;
    browser->page = page;
    browser->selected = 0;
    browser->count = 0;
    while (offset < browser->total && browser->count < BROWSER_ROWS) {
        const BrowserRow *row = sorted_row(browser, offset++);
        FsEntry *entry = &browser->entries[browser->count++];
        strcpy(entry->name, row->name);
        memcpy((unsigned char *)entry + offsetof(FsEntry, size), row->fields, sizeof(row->fields));
    }
    browser->has_next = offset < browser->total;
}

FsResult browser_load(Browser *browser, uint32_t page) {
    FsResult result;
    StorageDir *dir;
    StorageLocation location;
    uint64_t skip = (uint64_t)page * BROWSER_ROWS;
    bool end;
    unsigned count = 0;
    size_t capacity = 0;

    clear_rows(browser);
    browser_location(browser, &location);
    result = storage_opendir(&location, &dir);
    if (result == FS_OK) {
        while (count <= BROWSER_ROWS) {
            FsEntry *entry = &browser->entries[count];
            result = next_visible(browser, dir, entry, &end);
            if (result != FS_OK || end) break;
            if (browser->sort != BROWSER_UNSORTED) {
                result = index_entry(browser, entry, &capacity);
                if (result != FS_OK) break;
            } else if (skip) --skip;
            else ++count;
        }
        storage_closedir(dir);
    }
    if (result != FS_OK) {
        if (result == FS_NO_DEVICE) browser_clear(browser);
        else clear_rows(browser);
        return result;
    }
    if (browser->sort != BROWSER_UNSORTED) {
        if (browser->total > 1)
            qsort(browser->rows, browser->total, sizeof(*browser->rows), compare_rows);
        sorted_page(browser, page);
    } else {
        browser->page = page;
        browser->has_next = count > BROWSER_ROWS;
        browser->count = count > BROWSER_ROWS ? BROWSER_ROWS : count;
    }
    return FS_OK;
}

FsResult browser_search(Browser *browser, const char *filter) {
    if (strlen(filter) >= sizeof(browser->filter)) return FS_PATH_TOO_LONG;
    if (strcmp(filter, browser->filter)) {
        browser_marks_clear(&browser->marks);
        strcpy(browser->filter, filter);
    }
    return browser_load(browser, 0);
}

FsResult browser_sort(Browser *browser, BrowserSort sort) {
    browser->sort = sort;
    return browser_load(browser, 0);
}

static int compare_names(const void *left, const void *right) {
    return strcmp(*(char *const *)left, *(char *const *)right);
}

static size_t mark_index(const BrowserMarks *marks, const char *name) {
    size_t low = 0, high = marks->count;
    while (low < high) {
        size_t mid = low + (high - low) / 2;
        if (strcmp(marks->names[mid], name) < 0) low = mid + 1;
        else high = mid;
    }
    return low;
}

static bool marked(const BrowserMarks *marks, const char *name) {
    size_t i = mark_index(marks, name);
    return i < marks->count && !strcmp(marks->names[i], name);
}

bool browser_marked(const Browser *browser, unsigned row) {
    return row < browser->count && marked(&browser->marks, browser->entries[row].name);
}

static FsResult insert_mark(BrowserMarks *marks, const char *name, size_t i) {
    char *copy;
    size_t length = strlen(name) + 1;
    if (marks->count == marks->capacity) {
        char **names = grow(marks->names, &marks->capacity, sizeof(*names));
        if (!names) return FS_NO_MEMORY;
        marks->names = names;
    }
    copy = malloc(length);
    if (!copy) return FS_NO_MEMORY;
    memcpy(copy, name, length);
    memmove(marks->names + i + 1, marks->names + i, (marks->count - i) * sizeof(*marks->names));
    marks->names[i] = copy;
    ++marks->count;
    return FS_OK;
}

FsResult browser_toggle(Browser *browser) {
    BrowserMarks *marks = &browser->marks;
    const char *name;
    size_t i;
    if (!browser->count) return FS_NOT_FOUND;
    name = browser->entries[browser->selected].name;
    i = mark_index(marks, name);
    if (i == marks->count || strcmp(marks->names[i], name)) return insert_mark(marks, name, i);
    free(marks->names[i]);
    --marks->count;
    memmove(marks->names + i, marks->names + i + 1, (marks->count - i) * sizeof(*marks->names));
    return FS_OK;
}

FsResult browser_select_all(Browser *browser, bool invert) {
    BrowserMarks marks = {0};
    StorageLocation location;
    StorageDir *dir;
    FsResult result;
    FsEntry entry;
    bool end;
    browser_location(browser, &location);
    result = storage_opendir(&location, &dir);
    if (result == FS_OK) {
        while (result == FS_OK) {
            result = next_visible(browser, dir, &entry, &end);
            if (result != FS_OK || end) break;
            if (invert && marked(&browser->marks, entry.name)) continue;
            result = insert_mark(&marks, entry.name, marks.count);
        }
        storage_closedir(dir);
    }
    if (result != FS_OK) {
        browser_marks_clear(&marks);
        if (result == FS_NO_DEVICE) browser_clear(browser);
        return result;
    }
    if (marks.count > 1) qsort(marks.names, marks.count, sizeof(*marks.names), compare_names);
    browser_marks_clear(&browser->marks);
    browser->marks = marks;
    return FS_OK;
}

static FsResult move_page(Browser *browser, uint32_t page) {
    if (browser->sort == BROWSER_UNSORTED) return browser_load(browser, page);
    sorted_page(browser, page);
    return FS_OK;
}

FsResult browser_move(Browser *browser, int direction, bool whole_page) {
    FsResult result;
    if (!browser->count) return FS_OK;
    if (direction < 0) {
        if (!whole_page && browser->selected) {
            --browser->selected;
        } else if (browser->page) {
            result = move_page(browser, browser->page - 1);
            if (result != FS_OK) return result;
            if (!whole_page && browser->count) browser->selected = browser->count - 1;
        } else {
            browser->selected = 0;
        }
    } else {
        if (!whole_page && browser->selected + 1 < browser->count) {
            ++browser->selected;
        } else if (browser->has_next) {
            return move_page(browser, browser->page + 1);
        } else {
            browser->selected = browser->count - 1;
        }
    }
    return FS_OK;
}

FsResult browser_enter(Browser *browser) {
    size_t length, name_length;
    bool slash;
    FsResult result;
    const FsEntry *entry;
    if (!browser->count) return FS_OK;
    entry = &browser->entries[browser->selected];
    if (!entry->is_directory) return FS_OK;
    length = strlen(browser->path);
    name_length = strlen(entry->name);
    slash = browser->path[length - 1] != '/';
    if (length + slash + name_length >= sizeof(browser->path) ||
        (browser->kind == STORAGE_INTERNAL && length + slash + name_length >= 260))
        return FS_PATH_TOO_LONG;
    if (slash) browser->path[length] = '/';
    memcpy(browser->path + length + slash, entry->name, name_length + 1);
    browser_clear(browser);
    result = browser_load(browser, 0);
    if (result != FS_OK) browser->path[length] = '\0';
    return result;
}

FsResult browser_parent(Browser *browser) {
    StorageLocation location;
    StorageDir *dir;
    FsEntry entry;
    FsResult result;
    bool end = false, found = false;
    uint32_t index = 0;
    char name[sizeof(browser->entries[0].name)], *slash;
    if (browser_is_root(browser)) return FS_OK;
    slash = strrchr(browser->path, '/');
    strcpy(name, slash + 1);
    if (slash == browser->path + 2) slash[1] = '\0';
    else *slash = '\0';
    browser_clear(browser);
    if (browser->sort != BROWSER_UNSORTED) {
        result = browser_load(browser, 0);
        if (result != FS_OK) return result;
        for (index = 0; index < browser->total; ++index) {
            if (!strcmp(sorted_row(browser, index)->name, name)) {
                sorted_page(browser, index / BROWSER_ROWS);
                browser->selected = index % BROWSER_ROWS;
                break;
            }
        }
        return FS_OK;
    }
    browser_location(browser, &location);
    result = storage_opendir(&location, &dir);
    if (result != FS_OK) return result;
    while (result == FS_OK && !end) {
        result = next_visible(browser, dir, &entry, &end);
        if (result != FS_OK || end) break;
        if (!strcmp(entry.name, name)) { found = true; break; }
        ++index;
    }
    storage_closedir(dir);
    if (result != FS_OK) return result;
    result = browser_load(browser, found ? index / BROWSER_ROWS : 0);
    if (result == FS_OK && found && index % BROWSER_ROWS < browser->count)
        browser->selected = index % BROWSER_ROWS;
    return result;
}
