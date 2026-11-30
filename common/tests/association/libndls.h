#ifndef TEST_ASSOCIATION_LIBNDLS_H
#define TEST_ASSOCIATION_LIBNDLS_H

void cfg_open(void);
void cfg_close(void);
char *cfg_get(const char *key);
void cfg_register_fileext(const char *extension, const char *program);

#endif
