#ifndef NKITS_ERROR_H
#define NKITS_ERROR_H

#include <stddef.h>

typedef struct {
    const char *english, *chinese, *french;
} ErrorText;

const char *error_translate(const char *error, const ErrorText *messages, size_t message_count,
                            const ErrorText *operations, size_t operation_count,
                            char *text, size_t capacity);

#endif
