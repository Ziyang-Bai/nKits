#ifndef NEDIT_PINYIN_TEST_LIBNDLS_H
#define NEDIT_PINYIN_TEST_LIBNDLS_H

#include <stdbool.h>

bool nl_isstartup(void);
void _exit(int status) __attribute__((noreturn));
int show_msgbox(const char *title, const char *message);
const char *get_documents_dir(void);
void cfg_open_file(const char *path);
char *cfg_get(const char *key);
void cfg_close(void);

#endif
