#ifndef NKITS_INFORMATION_H
#define NKITS_INFORMATION_H

#include "language.h"

#define UI_INFORMATION_ROWS 9
#define UI_INFORMATION_ABOUT_ROWS 12

typedef struct {
    const char *section, *footer;
    const char *lines[UI_INFORMATION_ROWS];
    unsigned count, page, pages;
} UiInformationPage;

static inline unsigned ui_information_pages(unsigned count) {
    return count / UI_INFORMATION_ROWS + (count % UI_INFORMATION_ROWS != 0) +
        (UI_INFORMATION_ABOUT_ROWS + UI_INFORMATION_ROWS - 1) / UI_INFORMATION_ROWS;
}

/* Pure page data is shared by foreground and resident-callback renderers. */
void ui_information_page(UiInformationPage *out, UiLanguage language,
                         const char *program, const char *description,
                         const char *const help[][3], unsigned count,
                         const char *license, unsigned page);

#endif
