#ifndef NCONFIG_SAVE_TEST_LIBNDLS_H
#define NCONFIG_SAVE_TEST_LIBNDLS_H

#include <stdbool.h>
#include <stdint.h>

typedef struct { unsigned id; } t_key;
typedef enum { FALSE = 0, TRUE } BOOL;
struct s_ns_event {
    unsigned timestamp;
    unsigned short type, ascii;
    unsigned key, cursor_x, cursor_y, unknown;
    unsigned short modifiers;
    unsigned char click;
};
#define e_send_key_event 262
const char *get_documents_dir(void);
bool nl_isstartup(void);
void nl_set_resident(void);
void enable_relative_paths(char **args);
void wait_no_key_pressed(void);
int nl_exec(const char *path, int argc, char **argv);
void clear_cache(void);

#endif
