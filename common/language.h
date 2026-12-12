#ifndef NKITS_LANGUAGE_H
#define NKITS_LANGUAGE_H

typedef enum {
    UI_ENGLISH,
    UI_CHINESE,
    UI_FRENCH
} UiLanguage;

UiLanguage ui_language_init(void);
UiLanguage ui_language(void);
void ui_language_set(UiLanguage selected);
const char *ui_text(const char *english, const char *chinese, const char *french);
const char *ui_text_for(UiLanguage language, const char *english, const char *chinese, const char *french);
const char *ui_error(const char *english);

#endif
