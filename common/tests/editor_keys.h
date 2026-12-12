#ifndef TEST_EDITOR_KEYS_H
#define TEST_EDITOR_KEYS_H

#include "input.h"
#include "common/editor_keys.h"
#include "common/editor_symbols.h"
#include <libndls.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(test) do { if (!(test)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #test); exit(1); } } while (0)

typedef struct {
    unsigned ms;
    const t_key *a, *b, *c;
} Frame;

#define RELEASE {20, NULL, NULL, NULL}
#define HOLD(ms, k) {ms, &KEY_NSPIRE_##k, NULL, NULL}
#define TAP(k) HOLD(30, k), RELEASE
#define CHORD(ms, a, b) {ms, &KEY_NSPIRE_##a, &KEY_NSPIRE_##b, NULL}
#define PLAY(...) do { static const Frame sequence[] = {RELEASE, __VA_ARGS__}; \
    play(sequence, sizeof(sequence) / sizeof(sequence[0])); } while (0)

static const Frame *frame, *end;
static unsigned elapsed, clock_ms;

static void play(const Frame *sequence, size_t length) {
    frame = sequence;
    end = frame + length;
    clock_ms = elapsed = 0;
}

bool isKeyPressed(const t_key *key) {
    return (frame->a && frame->a->id == key->id) || (frame->b && frame->b->id == key->id) ||
           (frame->c && frame->c->id == key->id);
}

bool any_key_pressed(void) { return frame->a != NULL; }

void msleep(unsigned ms) {
    CHECK(ms > 0);
    clock_ms += ms;
    elapsed += ms;
    while (elapsed >= frame->ms) {
        elapsed -= frame->ms;
        ++frame;
        CHECK(frame < end);
    }
}

static void expect(InputAction action, uint32_t value) {
    InputEvent event = input_read();
    if (event.action != action || event.character != value) {
        fprintf(stderr, "at %u ms: got (%d,%u), expected (%d,%u)\n", clock_ms,
                event.action, event.character, action, value);
        exit(1);
    }
}

static void test_keys(void) {
    static const struct { const t_key *key; uint32_t value; } chars[] = {
        {&KEY_NSPIRE_0, '0'}, {&KEY_NSPIRE_1, '1'}, {&KEY_NSPIRE_2, '2'},
        {&KEY_NSPIRE_3, '3'}, {&KEY_NSPIRE_4, '4'}, {&KEY_NSPIRE_5, '5'},
        {&KEY_NSPIRE_6, '6'}, {&KEY_NSPIRE_7, '7'}, {&KEY_NSPIRE_8, '8'},
        {&KEY_NSPIRE_9, '9'}, {&KEY_NSPIRE_SPACE, ' '}, {&KEY_NSPIRE_PERIOD, '.'},
        {&KEY_NSPIRE_COMMA, ','}, {&KEY_NSPIRE_PLUS, '+'}, {&KEY_NSPIRE_MINUS, '-'},
        {&KEY_NSPIRE_MULTIPLY, '*'}, {&KEY_NSPIRE_DIVIDE, '/'}, {&KEY_NSPIRE_LP, '('},
        {&KEY_NSPIRE_RP, ')'}, {&KEY_NSPIRE_EQU, '='}, {&KEY_NSPIRE_NEGATIVE, '-'},
        {&KEY_NSPIRE_APOSTROPHE, '\''}, {&KEY_NSPIRE_COLON, ':'}, {&KEY_NSPIRE_BAR, '|'},
        {&KEY_NSPIRE_QUES, '?'}, {&KEY_NSPIRE_QUOTE, '"'}, {&KEY_NSPIRE_EE, 'E'},
        {&KEY_NSPIRE_EXP, '^'}, {&KEY_NSPIRE_FRAC, '/'}
    };
    for (size_t i = 0; i < sizeof(chars) / sizeof(chars[0]); ++i) {
        const Frame sequence[] = {RELEASE, {30, chars[i].key, NULL, NULL}, RELEASE,
                                  {30, &KEY_NSPIRE_SHIFT, chars[i].key, NULL}};
        play(sequence, 4);
        expect(INPUT_CHARACTER, chars[i].value);
        expect(INPUT_CHARACTER, chars[i].value);
    }
    PLAY(TAP(SHIFT), HOLD(900, A), RELEASE, TAP(A), TAP(SHIFT), TAP(SHIFT), TAP(B));
    expect(INPUT_MODIFIERS, EDITOR_SHIFT);
    expect(INPUT_CHARACTER, 'A');
    expect(INPUT_CHARACTER, 'a');
    expect(INPUT_MODIFIERS, EDITOR_SHIFT);
    expect(INPUT_MODIFIERS, 0);
    expect(INPUT_CHARACTER, 'b');
    PLAY(CHORD(30, SHIFT, A), HOLD(30, SHIFT), CHORD(30, SHIFT, B), RELEASE, TAP(C));
    expect(INPUT_CHARACTER, 'A');
    expect(INPUT_MODIFIERS, EDITOR_SHIFT);
    expect(INPUT_CHARACTER, 'B');
    expect(INPUT_CHARACTER, 'c');
    PLAY(TAP(CTRL), TAP(O), TAP(CTRL), TAP(CTRL), TAP(S));
    expect(INPUT_MODIFIERS, EDITOR_CTRL);
    expect(INPUT_OPEN, 0);
    expect(INPUT_MODIFIERS, EDITOR_CTRL);
    expect(INPUT_MODIFIERS, 0);
    expect(INPUT_CHARACTER, 's');
    PLAY(HOLD(50, CTRL), CHORD(700, CTRL, S), HOLD(600, S), RELEASE, TAP(A));
    expect(INPUT_MODIFIERS, EDITOR_CTRL);
    expect(INPUT_SAVE, 0);
    expect(INPUT_CHARACTER, 'a');
    PLAY(HOLD(30, CTRL), CHORD(30, CTRL, SHIFT), {50, &KEY_NSPIRE_CTRL, &KEY_NSPIRE_SHIFT, &KEY_NSPIRE_S}, RELEASE, TAP(A));
    expect(INPUT_MODIFIERS, EDITOR_CTRL);
    expect(INPUT_MODIFIERS, EDITOR_CTRL | EDITOR_SHIFT);
    expect(INPUT_SAVE_AS, 0);
    expect(INPUT_CHARACTER, 'a');
    PLAY(TAP(CTRL), TAP(SHIFT), TAP(A), CHORD(30, SHIFT, B), RELEASE, CHORD(30, CTRL, SHIFT), RELEASE, TAP(A));
    expect(INPUT_MODIFIERS, EDITOR_CTRL);
    expect(INPUT_MODIFIERS, EDITOR_CTRL | EDITOR_SHIFT);
    expect(INPUT_CAPS_LOCK, 1);
    expect(INPUT_CHARACTER, 'A');
    expect(INPUT_CHARACTER, 'b');
    expect(INPUT_MODIFIERS, EDITOR_CTRL | EDITOR_SHIFT);
    expect(INPUT_CAPS_LOCK, 0);
    expect(INPUT_CHARACTER, 'a');
    PLAY(HOLD(490, LEFT), HOLD(390, RIGHT), RELEASE, TAP(RIGHT));
    expect(INPUT_LEFT, 0); CHECK(clock_ms == 20);
    expect(INPUT_LEFT, 0); CHECK(clock_ms == 420);
    expect(INPUT_LEFT, 0); CHECK(clock_ms == 500);
    expect(INPUT_RIGHT, 0); CHECK(clock_ms == 510);
    expect(INPUT_RIGHT, 0); CHECK(clock_ms == 920);
    PLAY(HOLD(30, A), CHORD(30, A, B), HOLD(30, A), RELEASE, TAP(A));
    expect(INPUT_CHARACTER, 'a');
    expect(INPUT_CHARACTER, 'b');
    expect(INPUT_CHARACTER, 'a'); CHECK(clock_ms == 130);
    PLAY(CHORD(50, CTRL, SPACE), RELEASE, CHORD(50, CTRL, MULTIPLY));
    expect(INPUT_CHARACTER, '_');
    expect(INPUT_CHARACTER, '"');
    PLAY(CHORD(30, CTRL, LEFT), RELEASE, CHORD(30, CTRL, RIGHT), RELEASE,
         CHORD(30, CTRL, N), RELEASE, CHORD(30, CTRL, R), RELEASE, CHORD(30, CTRL, G), RELEASE,
         HOLD(700, MENU), RELEASE, TAP(ESC));
    expect(INPUT_HOME, 0); expect(INPUT_END, 0);
    expect(INPUT_NEW, 0); expect(INPUT_RELOAD, 0); expect(INPUT_GOTO, 0);
    expect(INPUT_MENU, 0); expect(INPUT_EXIT, 0);
}

#endif
