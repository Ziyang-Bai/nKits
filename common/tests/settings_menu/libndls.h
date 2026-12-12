#ifndef NKITS_SETTINGS_MENU_TEST_LIBNDLS_H
#define NKITS_SETTINGS_MENU_TEST_LIBNDLS_H

#include <stdbool.h>
#include <stdint.h>

typedef struct { int id; } t_key;
struct s_ns_event;
enum { e_get_res_string };
extern int is_cm, is_cx2;
int hwtype(void);
unsigned nl_ndless_rev(void);

#endif
