#include "engine.h"

#include <string.h>

typedef struct {
    uint32_t rank, boundaries;
} PinyinWord;

typedef struct {
    uint32_t key, first, count;
} PinyinKey;


typedef struct {
    uint32_t first_child, first_word;
    uint16_t syllable, child_count;
} PinyinNode;
#include "dictionary.inc"

static const PinyinKey *find_key(const char *key) {
    size_t first = 0, end = sizeof(pinyin_keys) / sizeof(*pinyin_keys);
    while (first < end) {
        size_t mid = first + (end - first) / 2;
        int cmp = strcmp(key, pinyin_strings + pinyin_keys[mid].key);
        if (cmp < 0) end = mid;
        else if (cmp > 0) first = mid + 1;
        else return &pinyin_keys[mid];
    }
    return NULL;
}

typedef struct {
    const char *key;
    size_t length;
    uint32_t boundaries;
    const PinyinOptions *options;
} PinyinMatch;

PinyinPhrases pinyin_phrases;

static uint32_t matches[(sizeof(pinyin_texts) / sizeof(*pinyin_texts) + 31) / 32];
static uint32_t transitions[sizeof(pinyin_syllables) / sizeof(*pinyin_syllables)]
    [PINYIN_MAX_LETTERS];
static uint32_t computed[sizeof(pinyin_syllables) / sizeof(*pinyin_syllables)];

static const char *word_text(uint32_t rank) {
    return pinyin_strings + pinyin_texts[rank];
}

static uint32_t match_segment(const PinyinMatch *match, size_t start,
        const char *initial, size_t first, const char *final, size_t last) {
    size_t count = first + last;
    if (!count || count > match->length - start) return 0;
    if ((match->boundaries >> start) & (((uint32_t)1 << (count - 1)) - 1)) return 0;
    if (memcmp(match->key + start, initial, first) ||
        memcmp(match->key + start + first, final, last)) return 0;
    return (uint32_t)1 << (start + count);
}

static uint32_t match_syllable(const PinyinMatch *match, unsigned syllable, size_t start) {
    const char *text = pinyin_strings + pinyin_syllables[syllable];
    const char *initials[2] = {text, NULL}, *finals[2];
    size_t first[2], last[2], length, i, j;
    char fuzzy[PINYIN_MAX_LETTERS + 2];
    uint32_t ends = 0, bit = (uint32_t)1 << start;
    if (computed[syllable] & bit) return transitions[syllable][start];
    length = strlen(text);
    first[0] = strchr("aeiouv", text[0]) ? 0 : 1;
    if (length > 1 && strchr("zcs", text[0]) && text[1] == 'h') first[0] = 2;
    first[1] = 0;
    finals[0] = text + first[0];
    finals[1] = NULL;
    last[0] = length - first[0];
    last[1] = 0;
    for (i = 0; i < PINYIN_FUZZY_COUNT; ++i) {
        const PinyinFuzzyPair *pair = &pinyin_fuzzy_pairs[i];
        if (!(match->options->fuzzy & pair->flag)) continue;
        const char *from = pair->first, *to = pair->second;
        size_t from_size = strlen(from), to_size = strlen(to);
        if (pair->flag & (PINYIN_FUZZY_Z_ZH | PINYIN_FUZZY_C_CH |
                PINYIN_FUZZY_S_SH | PINYIN_FUZZY_N_L | PINYIN_FUZZY_F_H)) {
            if (first[0] == to_size && !memcmp(text, to, to_size)) {
                from = pair->second;
                to = pair->first;
                from_size = to_size;
                to_size = strlen(to);
            }
            if (first[0] == from_size && !memcmp(text, from, from_size)) {
                initials[1] = to;
                first[1] = to_size;
            }
        } else {
            if (last[0] >= to_size &&
                !memcmp(text + length - to_size, to, to_size)) {
                from = pair->second;
                to = pair->first;
                from_size = to_size;
                to_size = strlen(to);
            }
            if (last[0] >= from_size &&
                !memcmp(text + length - from_size, from, from_size)) {
                size_t prefix = last[0] - from_size;
                memcpy(fuzzy, finals[0], prefix);
                memcpy(fuzzy + prefix, to, to_size);
                finals[1] = fuzzy;
                last[1] = prefix + to_size;
            }
        }
    }
    for (i = 0; i < 2 && initials[i]; ++i) {
        for (j = 0; j < 2 && finals[j]; ++j)
            ends |= match_segment(match, start, initials[i], first[i], finals[j], last[j]);
        if (match->options->abbreviation) {
            /* Both z and zh abbreviate zhong; zero initials use the first vowel. */
            size_t count = first[i] ? first[i] : 1;
            ends |= match_segment(match, start, initials[i], 1, "", 0);
            if (count > 1)
                ends |= match_segment(match, start, initials[i], count, "", 0);
        }
    }
    computed[syllable] |= bit;
    transitions[syllable][start] = ends;
    return ends;
}

static void match_words(const PinyinMatch *match, size_t index, uint32_t positions,
        uint32_t *best) {
    const PinyinNode *node = &pinyin_nodes[index];
    uint32_t finish = (uint32_t)1 << match->length;
    size_t i;
    if (best) {
        if (node->first_word < node[1].first_word) {
            uint32_t rank = pinyin_node_words[node->first_word], ends = positions;
            while (ends) {
                unsigned end = (unsigned)__builtin_ctz(ends);
                if (rank < best[end]) best[end] = rank;
                ends &= ends - 1;
            }
        }
    } else if (positions & finish) {
        for (i = node->first_word; i < node[1].first_word; ++i) {
            uint32_t rank = pinyin_node_words[i];
            matches[rank / 32] |= (uint32_t)1 << (rank % 32);
        }
    }
    positions &= ~finish;
    if (!positions) return;
    for (i = node->first_child; i < (size_t)node->first_child + node->child_count; ++i) {
        uint32_t remaining = positions, ends = 0;
        while (remaining) {
            unsigned start = (unsigned)__builtin_ctz(remaining);
            ends |= match_syllable(match, pinyin_nodes[i].syllable, start);
            remaining &= remaining - 1;
        }
        if (ends) match_words(match, i, ends, best);
    }
}

static size_t lookup_options(const PinyinMatch *match, const PinyinKey *entry) {
    static char key[PINYIN_MAX_LETTERS + 1];
    static uint32_t boundaries;
    static PinyinOptions options;
    static bool valid;
    static size_t total;
    size_t i;
    if (!valid || strcmp(key, match->key) || boundaries != match->boundaries ||
        options.abbreviation != match->options->abbreviation || options.fuzzy != match->options->fuzzy) {
        memset(computed, 0, sizeof(computed));
        memset(matches, 0, sizeof(matches));
        match_words(match, 0, 1, NULL);
        if (entry) {
            for (i = entry->first; i < (size_t)entry->first + entry->count; ++i) {
                const PinyinWord *word = &pinyin_words[i];
                if ((word->boundaries & match->boundaries) != match->boundaries) continue;
                matches[word->rank / 32] &= ~((uint32_t)1 << (word->rank % 32));
            }
        }
        total = 0;
        for (i = 0; i < sizeof(matches) / sizeof(*matches); ++i)
            total += (size_t)__builtin_popcount(matches[i]);
        strcpy(key, match->key);
        boundaries = match->boundaries;
        options = *match->options;
        valid = true;
    }
    return total;
}

static const char *composed_word(const PinyinMatch *match);

static bool promoted(const char *const *phrases, size_t count, const char *text) {
    for (size_t i = 0; i < count; ++i)
        if (!strcmp(phrases[i], text)) return true;
    return false;
}

static void lookup_words(const PinyinMatch *match, const PinyinKey *entry,
                         size_t page, ImeView *view) {
    const char *phrases[PINYIN_PHRASE_LIMIT];
    const char *composed = NULL;
    size_t count = 0, exact = 0, extra = 0;
    for (unsigned i = 0; i < pinyin_phrases.count; ++i) {
        const PinyinPhrase *phrase = &pinyin_phrases.items[i];
        if (!strcmp(phrase->key, match->key)) phrases[count++] = phrase->text;
    }
    if (match->options->abbreviation || match->options->fuzzy)
        extra = lookup_options(match, entry);
    if (extra && count) {
        for (size_t i = 0; i < sizeof(matches) / sizeof(*matches); ++i)
            for (uint32_t bits = matches[i]; bits; bits &= bits - 1)
                if (promoted(phrases, count, word_text(i * 32 + __builtin_ctz(bits)))) --extra;
    }
    for (unsigned pass = 0; pass < 2; ++pass) {
        size_t seen = 0, skip = view->page * NEDIT_IME_CANDIDATES;
        if (pass) {
            for (; seen < count; ++seen) {
                if (seen < skip) continue;
                view->candidates[view->count++] = phrases[seen];
                if (view->count == NEDIT_IME_CANDIDATES) return;
            }
        }
        if (entry && (!pass || skip < count + exact)) {
            uint32_t previous = UINT32_MAX;
            for (size_t i = entry->first; i < (size_t)entry->first + entry->count; ++i) {
                const PinyinWord *word = &pinyin_words[i];
                if ((word->boundaries & match->boundaries) != match->boundaries ||
                    word->rank == previous) continue;
                previous = word->rank;
                if (promoted(phrases, count, word_text(previous))) continue;
                if (!pass) ++exact;
                else if (seen++ >= skip) {
                    view->candidates[view->count++] = word_text(previous);
                    if (view->count == NEDIT_IME_CANDIDATES) return;
                }
            }
        }
        if (!pass) {
            if (!exact && !extra) {
                composed = composed_word(match);
                if (composed && promoted(phrases, count, composed)) composed = NULL;
            }
            view->total = count + exact + extra + (composed != NULL);
            if (!view->total) return;
            size_t last = (view->total - 1) / NEDIT_IME_CANDIDATES;
            view->page = page < last ? page : last;
        }
    }
    if (composed) view->candidates[view->count++] = composed;
    if (!extra) return;
    size_t seen = count + exact;
    for (size_t i = 0; i < sizeof(matches) / sizeof(*matches); ++i) {
        for (uint32_t bits = matches[i]; bits; bits &= bits - 1) {
            uint32_t rank = i * 32 + __builtin_ctz(bits);
            if (promoted(phrases, count, word_text(rank)) || seen++ < view->page * NEDIT_IME_CANDIDATES)
                continue;
            view->candidates[view->count++] = word_text(rank);
            if (view->count == NEDIT_IME_CANDIDATES) return;
        }
    }
}

static void compose_parts(const uint32_t *words, const unsigned char *next,
        size_t length, char *text, size_t capacity, ImeView *view) {
    size_t start, used = 0;
    for (start = 0; start < length; start = next[start]) {
        const char *word = word_text(words[start]);
        size_t size = strlen(word);
        if (size >= capacity - used) return;
        memcpy(text + used, word, size);
        used += size;
    }
    text[used] = '\0';
    view->candidates[0] = text;
    view->count = view->total = 1;
}

static void lookup_parts(const char *key, size_t length, uint32_t boundaries, ImeView *view) {
    static char text[PINYIN_MAX_LETTERS * 3 + 1];
    uint32_t words[PINYIN_MAX_LETTERS];
    unsigned char parts[PINYIN_MAX_LETTERS + 1], next[PINYIN_MAX_LETTERS];
    size_t start = length;
    memset(parts, 255, sizeof(parts));
    parts[length] = 0;
    while (start) {
        size_t end;
        --start;
        for (end = length; end > start; --end) {
            char segment[PINYIN_MAX_LETTERS + 1];
            const PinyinKey *entry;
            size_t i, count = end - start;
            uint32_t mask;
            if (parts[end] == 255 || parts[end] + 1 >= parts[start]) continue;
            memcpy(segment, key + start, count);
            segment[count] = '\0';
            entry = find_key(segment);
            if (!entry) continue;
            mask = (boundaries >> start) & (((uint32_t)1 << (count - 1)) - 1);
            for (i = entry->first; i < (size_t)entry->first + entry->count; ++i) {
                if ((pinyin_words[i].boundaries & mask) != mask) continue;
                words[start] = pinyin_words[i].rank;
                parts[start] = (unsigned char)(parts[end] + 1);
                next[start] = (unsigned char)end;
                break;
            }
        }
    }
    if (parts[0] == 255) return;
    /* Prefer whole dictionary words, then longer words on equal-length paths. */
    compose_parts(words, next, length, text, sizeof(text), view);
}

static void lookup_option_parts(const PinyinMatch *match, ImeView *view) {
    static char text[PINYIN_MAX_LETTERS * 3 + 1];
    uint32_t words[PINYIN_MAX_LETTERS], best[PINYIN_MAX_LETTERS + 1];
    unsigned char parts[PINYIN_MAX_LETTERS + 1], next[PINYIN_MAX_LETTERS];
    size_t start = match->length, end;
    memset(parts, 255, sizeof(parts));
    parts[start] = 0;
    while (start) {
        --start;
        memset(best, 255, sizeof(best));
        match_words(match, 0, (uint32_t)1 << start, best);
        for (end = match->length; end > start; --end) {
            if (best[end] == UINT32_MAX || parts[end] == 255 ||
                parts[end] + 1 >= parts[start]) continue;
            parts[start] = (unsigned char)(parts[end] + 1);
            next[start] = (unsigned char)end;
            words[start] = best[end];
        }
    }
    if (parts[0] == 255) return;
    compose_parts(words, next, match->length, text, sizeof(text), view);
}

static const char *composed_word(const PinyinMatch *match) {
    ImeView parts = {0};
    lookup_parts(match->key, match->length, match->boundaries, &parts);
    if (!parts.total && (match->options->abbreviation || match->options->fuzzy))
        lookup_option_parts(match, &parts);
    return parts.candidates[0];
}

void pinyin_lookup(const char *preedit, size_t page, const PinyinOptions *options, ImeView *view) {
    char key[PINYIN_MAX_LETTERS + 1];
    uint32_t boundaries = 0;
    size_t length = 0, i;
    const PinyinKey *entry;
    bool separator = true;
    memset(view, 0, sizeof(*view));
    view->preedit = preedit;
    for (i = 0; preedit[i]; ++i) {
        unsigned char c = (unsigned char)preedit[i];
        if (c == '\'') {
            if (separator) return;
            boundaries |= (uint32_t)1 << (length - 1);
            separator = true;
        } else {
            if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
            if (c < 'a' || c > 'z' || length == PINYIN_MAX_LETTERS) return;
            key[length++] = (char)c;
            separator = false;
        }
    }
    if (separator) return;
    key[length] = '\0';
    entry = find_key(key);
    PinyinMatch match = {key, length, boundaries, options};
    lookup_words(&match, entry, page, view);
}

void pinyin_reset(PinyinState *state) {
    state->length = state->letters = state->page = state->selected = 0;
    state->preedit[0] = '\0';
}

void pinyin_view(PinyinState *state, const PinyinOptions *options, ImeView *view) {
    pinyin_lookup(state->preedit, state->page, options, view);
    state->page = view->page;
    if (state->selected >= view->count) state->selected = 0;
    view->selected = state->selected;
}

PinyinResult pinyin_step(PinyinState *state, const ImeView *view, PinyinEvent event,
        PinyinCommit commit, void *context) {
    unsigned choice;
    if (event.action == PINYIN_ACTION_NEXT) {
        pinyin_reset(state);
        return PINYIN_NEXT;
    }
    if (event.action == PINYIN_ACTION_TEXT) {
        uint32_t c = event.character;
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        if (c >= 'a' && c <= 'z') {
            if (state->letters < PINYIN_MAX_LETTERS) {
                state->preedit[state->length++] = (char)c;
                state->preedit[state->length] = '\0';
                ++state->letters;
                state->page = state->selected = 0;
            }
            return PINYIN_CONSUMED;
        }
        if (c == '\'' && state->length && state->preedit[state->length - 1] != '\'') {
            state->preedit[state->length++] = '\'';
            state->preedit[state->length] = '\0';
            state->page = state->selected = 0;
            return PINYIN_CONSUMED;
        }
    }
    if (!state->length) return PINYIN_FORWARD;
    if (event.action == PINYIN_ACTION_EXIT) {
        pinyin_reset(state);
    } else if (event.action == PINYIN_ACTION_BACKSPACE) {
        if (state->preedit[--state->length] != '\'') --state->letters;
        state->preedit[state->length] = '\0';
        state->page = state->selected = 0;
    } else if (event.action == PINYIN_ACTION_LEFT) {
        if (state->page) --state->page;
        state->selected = 0;
    } else if (event.action == PINYIN_ACTION_RIGHT) {
        if (view->total && state->page < (view->total - 1) / NEDIT_IME_CANDIDATES)
            ++state->page;
        state->selected = 0;
    } else if (event.action == PINYIN_ACTION_UP) {
        if (state->selected) --state->selected;
        else if (state->page) {
            --state->page;
            state->selected = NEDIT_IME_CANDIDATES - 1;
        }
    } else if (event.action == PINYIN_ACTION_DOWN) {
        if (state->selected + 1 < view->count) ++state->selected;
        else if (view->total && state->page < (view->total - 1) / NEDIT_IME_CANDIDATES) {
            ++state->page;
            state->selected = 0;
        }
    } else {
        bool forward = false;
        choice = NEDIT_IME_CANDIDATES;
        if (event.action == PINYIN_ACTION_NEWLINE ||
            (event.action == PINYIN_ACTION_TEXT && event.character == ' '))
            choice = state->selected;
        else if (event.action == PINYIN_ACTION_TEXT &&
                 event.character >= '1' && event.character <= '5')
            choice = (unsigned)(event.character - '1');
        else if (event.action == PINYIN_ACTION_COMMAND) {
            choice = state->selected;
            forward = true;
        }
        if (choice < view->count && commit(context,
                view->candidates[choice], strlen(view->candidates[choice]))) {
            pinyin_reset(state);
            if (forward) return PINYIN_FORWARD;
        }
    }
    return PINYIN_CONSUMED;
}

int pinyin_run(ImeHost *host, const PinyinOptions *options) {
    PinyinState state;
    ImeView view;
    if (!host || host->abi != NEDIT_IME_ABI || host->size < sizeof(*host) ||
        !host->read || !host->commit || !host->forward || !host->draw) return -1;
    pinyin_reset(&state);
    for (;;) {
        InputEvent event;
        PinyinEvent input;
        PinyinResult result;
        pinyin_view(&state, options, &view);
        host->draw(host->context, &view);
        event = host->read(host->context);
        if (event.action == INPUT_MODIFIERS || event.action == INPUT_CAPS_LOCK) {
            if (!host->forward(host->context, event)) return 0;
            continue;
        }
        input.character = event.action == INPUT_CHARACTER ? event.character : 0;
        switch (event.action) {
            case INPUT_NONE: input.action = PINYIN_ACTION_NONE; break;
            case INPUT_CHARACTER: input.action = PINYIN_ACTION_TEXT; break;
            case INPUT_IME_NEXT: input.action = PINYIN_ACTION_NEXT; break;
            case INPUT_EXIT: input.action = PINYIN_ACTION_EXIT; break;
            case INPUT_BACKSPACE: input.action = PINYIN_ACTION_BACKSPACE; break;
            case INPUT_LEFT:
            case INPUT_PAGE_UP: input.action = PINYIN_ACTION_LEFT; break;
            case INPUT_RIGHT:
            case INPUT_PAGE_DOWN: input.action = PINYIN_ACTION_RIGHT; break;
            case INPUT_UP: input.action = PINYIN_ACTION_UP; break;
            case INPUT_DOWN: input.action = PINYIN_ACTION_DOWN; break;
            case INPUT_NEWLINE: input.action = PINYIN_ACTION_NEWLINE; break;
            default: input.action = PINYIN_ACTION_COMMAND; break;
        }
        result = pinyin_step(&state, &view, input, host->commit, host->context);
        if (result == PINYIN_FORWARD) {
            if (!host->forward(host->context, event)) return 0;
        } else if (result == PINYIN_NEXT) {
            memset(&view, 0, sizeof(view));
            view.preedit = "";
            host->draw(host->context, &view);
            return 1;
        }
    }
}
