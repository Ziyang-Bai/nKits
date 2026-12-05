#include "common/ui.h"

#include <assert.h>
#include <limits.h>
#include <libndls.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

unsigned canvas_irq;
static unsigned live, waits, dialogs;
static const uint16_t *expected, *reply;
static bool accepted;

static size_t length_u16(const uint16_t *text) {
    size_t length = 0;
    while (text[length]) ++length;
    return length;
}

static void equal_u16(const char *text, const uint16_t *value) {
    const uint16_t *actual = (const uint16_t *)text;
    size_t length = length_u16(value);
    assert(length_u16(actual) == length);
    assert(!memcmp(actual, value, (length + 1) * sizeof(*value)));
}

String string_new(void) {
    String string = calloc(1, sizeof(*string));
    assert(string);
    ++live;
    return string;
}

void string_set_utf16(String string, const char *text) {
    const uint16_t *value = (const uint16_t *)text;
    size_t size = (length_u16(value) + 1) * sizeof(*value);
    char *copy = malloc(size);
    assert(copy);
    memcpy(copy, text, size);
    free(string->str);
    string->str = copy;
}

void string_free(String string) {
    assert(live);
    --live;
    free(string->str);
    free(string);
}

void wait_no_key_pressed(void) {
    assert(canvas_irq & 0x80u);
    ++waits;
}

int _show_msgUserInput(int flags, String *fields, const char *title, const char *message) {
    static const uint16_t heading[] = {'I', 'n', 'p', 'u', 't', 0};
    static const uint16_t prompt[] = {'V', 'a', 'l', 'u', 'e', 0};
    assert(!flags);
    assert(!canvas_irq);
    assert(live == 3);
    equal_u16(title, heading);
    equal_u16(message, prompt);
    equal_u16(fields[0]->str, prompt);
    equal_u16(fields[1]->str, expected);
    string_set_utf16(fields[1], (const char *)reply);
    ++dialogs;
    return accepted;
}

static bool run_input(const char *initial, const uint16_t *initial_u16,
                      const uint16_t *response, bool accept, char *output, size_t capacity) {
    unsigned mask = canvas_irq, before = dialogs, before_waits = waits;
    expected = initial_u16;
    reply = response;
    accepted = accept;
    bool result = ui_input_text("Input", "Value", initial, output, capacity);
    assert(canvas_irq == mask);
    assert(dialogs == before + 1);
    assert(waits == before_waits + 2);
    assert(!live);
    return result;
}

static void short_input(void) {
    static const uint16_t initial[] = {'b', 'e', 'f', 'o', 'r', 'e', 0};
    static const uint16_t response[] = {'a', 'f', 't', 'e', 'r', 0};
    static const uint16_t empty[] = {0};
    char output[32] = "before";
    assert(run_input(output, initial, response, true, output, sizeof(output)));
    assert(!strcmp(output, "after"));
    assert(run_input(NULL, empty, empty, true, output, sizeof(output)));
    assert(!*output);
    strcpy(output, "before");
    assert(!run_input(output, initial, response, false, output, sizeof(output)));
    assert(!strcmp(output, "before"));
}

static void unicode_input(void) {
    static const uint16_t initial[] = {0x4e2d, 0x6587, 0xd83d, 0xde00, 0};
    static const uint16_t response[] = {0x00e9, 0x4e2d, 0xd83d, 0xde42, 0};
    static const uint16_t invalid[] = {0xd800, 'x', 0xdc00, 0};
    static const uint16_t empty[] = {0};
    char output[32];
    assert(run_input("\xe4\xb8\xad\xe6\x96\x87\xf0\x9f\x98\x80", initial,
                     response, true, output, sizeof(output)));
    assert(!strcmp(output, "\xc3\xa9\xe4\xb8\xad\xf0\x9f\x99\x82"));
    assert(run_input("", empty, invalid, true, output, sizeof(output)));
    assert(!strcmp(output, "\xef\xbf\xbdx\xef\xbf\xbd"));
}

static void long_input(void) {
    const size_t length = 60000;
    char *initial = malloc(length + 1), *output = malloc(length + 1);
    uint16_t *initial_u16 = malloc((length + 1) * sizeof(*initial_u16));
    uint16_t *response = malloc((length + 1) * sizeof(*response));
    assert(initial && output && initial_u16 && response);
    memset(initial, 'a', length);
    initial[length] = 0;
    for (size_t i = 0; i < length; ++i) {
        initial_u16[i] = 'a';
        response[i] = 'b';
    }
    initial_u16[length] = response[length] = 0;
    assert(run_input(initial, initial_u16, response, true, output, length + 1));
    assert(strlen(output) == length);
    for (size_t i = 0; i < length; ++i) assert(output[i] == 'b');
    memcpy(output, initial, length + 1);
    assert(!run_input(output, initial_u16, response, false, output, length + 1));
    assert(!memcmp(output, initial, length + 1));
    assert(!run_input(initial, initial_u16, response, true, output, length));
    assert(!memcmp(output, initial, length + 1));
    free(response);
    free(initial_u16);
    free(output);
    free(initial);
}

static void small_output(void) {
    static const uint16_t empty[] = {0};
    static const uint16_t response[] = {0x4e2d, 0x6587, 0};
    static const uint16_t too_long[] = {'a', 'b', 'c', 'd', 0};
    char output[4] = "old";
    assert(!run_input("", empty, response, true, output, sizeof(output)));
    assert(!strcmp(output, "old"));
    assert(!run_input("", empty, too_long, true, output, sizeof(output)));
    assert(!strcmp(output, "old"));
    unsigned before = dialogs, before_waits = waits;
    assert(!ui_input_text("Input", "Value", "", output, 0));
    assert(!ui_input_text("Input", "Value", "", output, (size_t)INT_MAX + 1));
    assert(!ui_input_text("Input", "Value", "", output, SIZE_MAX));
    assert(!strcmp(output, "old"));
    assert(dialogs == before && waits == before_waits && !live);
}

int main(void) {
    const unsigned masks[] = {0, 0x80u, 0xc0u};
    for (unsigned i = 0; i < sizeof(masks) / sizeof(*masks); ++i) {
        canvas_irq = masks[i];
        short_input();
        unicode_input();
        long_input();
        small_output();
    }
    puts("input tests passed");
    return 0;
}
