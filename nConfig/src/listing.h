#ifndef NCONFIG_LISTING_H
#define NCONFIG_LISTING_H

#include "../../common/ui.h"
#include <string.h>

/* The first five words of a native 28-byte document tree item. */
typedef struct {
    const char *name;
    unsigned directory, expanded, size, modified;
} ListingItem;

typedef struct {
    unsigned sort;
    bool descending, smart, show_hidden;
    char *hidden;
} Listing;

/* The extension ends before a lowercase .tns, even when the stem has none. */
static inline size_t listing_extension(const char *name, const char **ext) {
    const char *end = name + strlen(name);
    if (end - name > 4 && !strcmp(end - 4, ".tns")) end -= 4;
    const char *p = end;
    while (p > name && p[-1] != '.') --p;
    *ext = p - name > 1 ? p : end;
    return end - *ext;
}

bool listing_load(Listing *list, const char **error);
bool listing_wrapped(const char *name);
int listing_compare(const Listing *list, const ListingItem *a, const ListingItem *b);
bool listing_excluded(const Listing *list, const char *relative);
const Listing *documents_listing(void);
bool documents_reload(const char **error);

bool listing_hidden(const char *path);
void listing_toggle(const char *path);
void listing_page(UiCanvas *canvas);

#endif
