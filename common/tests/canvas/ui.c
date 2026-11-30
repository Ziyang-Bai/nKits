#include "../../ui.h"
#include "../../../version.h"
#include <stddef.h>
#include <ctype.h>
#include <errno.h>
#include <libndls.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern unsigned canvas_irq;

static void canvas_asm(const char *instruction, unsigned *value) {
    if (strstr(instruction, "mrs")) *value = canvas_irq;
    else canvas_irq = *value;
}

/* Substitute CPSR access only; compile the real canvas and port code below. */
#define __asm__
#define volatile(...) canvas_asm(#__VA_ARGS__, &value)
#include "../../ui.c"
#undef volatile
#undef __asm__
