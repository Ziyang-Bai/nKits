#include "engine.h"
#include "../src/utf8.h"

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

#define KEY_COUNT (sizeof(pinyin_keys) / sizeof(*pinyin_keys))

static const PinyinKey *find_key(const char *key, bool prefix) {
    size_t first = 0, end = KEY_COUNT;
    while (first < end) {
        size_t mid = first + (end - first) / 2;
        int cmp = strcmp(key, pinyin_strings + pinyin_keys[mid].key);
        if (cmp < 0) end = mid;
        else if (cmp > 0) first = mid + 1;
        else return &pinyin_keys[mid];
    }
    return prefix ? pinyin_keys + first : NULL;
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
static uint32_t endings[PINYIN_MAX_LETTERS];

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
    endings[start] |= ends;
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
        memset(endings, 0, sizeof(endings));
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

/* Keep only transitions from which the end is reachable, then take the
   longest matching syllable at each step, including abbreviated initials. */
static uint32_t option_boundaries(size_t length) {
    uint32_t valid = (uint32_t)1 << length, split = 0;
    for (size_t i = length; i; --i)
        if (endings[i - 1] & valid) valid |= (uint32_t)1 << (i - 1);
    for (unsigned i = 0; i < length && (endings[i] & valid);) {
        i = 31u - __builtin_clz(endings[i] & valid);
        if (i < length) split |= (uint32_t)1 << (i - 1);
    }
    return split;
}

static const char *composed_word(const PinyinMatch *match, PinyinChoice *choice);

static bool promoted(const char *const *phrases, size_t count, const char *text) {
    for (size_t i = 0; i < count; ++i)
        if (!strcmp(phrases[i], text)) return true;
    return false;
}

static void offer(ImeView *view, PinyinChoice *choices, const char *text, PinyinChoice choice) {
    if (view->total++ / NEDIT_IME_CANDIDATES != view->page) return;
    if (choices) choices[view->count] = choice;
    view->candidates[view->count++] = text;
}

static uint32_t lookup_words(const PinyinMatch *match, bool whole,
                             ImeView *view, PinyinChoice *choices) {
    static const char *phrases[2 * PINYIN_PHRASE_LIMIT];
    const PinyinKey *entry = find_key(match->key, false);
    uint16_t options = match->options->fuzzy |
        (match->options->abbreviation ? PINYIN_LEARN_ABBREVIATION : 0);
    PinyinChoice choice = {.letters = match->length, .personal = true};
    size_t count = 0;
    for (unsigned i = 0; i < pinyin_phrases.count; ++i) {
        const PinyinPhrase *phrase = &pinyin_phrases.items[i];
        if (strcmp(phrase->key, match->key)) continue;
        phrases[count++] = phrase->text;
        offer(view, choices, phrase->text, choice);
    }
    choice.personal = false;
    uint32_t split = 0;
    bool learned = false;
    for (unsigned i = pinyin_learning->count; i; --i) {
        const PinyinLearned *word = &pinyin_learning->items[i - 1];
        if ((word->options & ~options) ||
            (word->boundaries & match->boundaries) != match->boundaries ||
            strcmp(word->phrase.key, match->key) ||
            promoted(phrases, count, word->phrase.text)) continue;
        if (!learned) split = word->boundaries;
        learned = true;
        choice.boundaries = word->boundaries;
        choice.options = word->options;
        phrases[count++] = word->phrase.text;
        offer(view, choices, word->phrase.text, choice);
    }
    bool exact = false;
    choice.options = 0;
    if (entry) {
        uint32_t previous = UINT32_MAX;
        for (size_t i = entry->first; i < (size_t)entry->first + entry->count; ++i) {
            const PinyinWord *word = &pinyin_words[i];
            if ((word->boundaries & match->boundaries) != match->boundaries ||
                word->rank == previous) continue;
            if (!exact && !learned) split = word->boundaries;
            exact = true;
            previous = word->rank;
            if (promoted(phrases, count, word_text(previous))) continue;
            choice.boundaries = word->boundaries;
            offer(view, choices, word_text(previous), choice);
        }
    }
    size_t extra = options ? lookup_options(match, entry) : 0;
    if (extra) {
        choice.options = options;
        choice.boundaries = option_boundaries(match->length);
        if (!exact && !learned) split = choice.boundaries;
        if (!count && (view->count == NEDIT_IME_CANDIDATES ||
            view->total + extra <= view->page * NEDIT_IME_CANDIDATES)) {
            view->total += extra;
            return split;
        }
        for (size_t i = 0; i < sizeof(matches) / sizeof(*matches); ++i) {
            uint32_t bits = matches[i];
            if (!bits) continue;
            if (!count && (view->count == NEDIT_IME_CANDIDATES ||
                    view->total + 32 <= view->page * NEDIT_IME_CANDIDATES)) {
                view->total += __builtin_popcount(bits);
                continue;
            }
            for (; bits; bits &= bits - 1) {
                const char *text = word_text(i * 32 + __builtin_ctz(bits));
                if (!promoted(phrases, count, text)) offer(view, choices, text, choice);
            }
        }
    } else if (whole && !exact) {
        const char *text = composed_word(match, &choice);
        if (text) {
            if (!learned) split = choice.boundaries;
            if (!promoted(phrases, count, text)) offer(view, choices, text, choice);
        }
    }
    return split;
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

static void lookup_parts(const char *key, size_t length, uint32_t boundaries,
                         ImeView *view, uint32_t *split) {
    static char text[PINYIN_MAX_LETTERS * 3 + 1];
    uint32_t words[PINYIN_MAX_LETTERS], cuts[PINYIN_MAX_LETTERS];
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
            entry = find_key(segment, false);
            if (!entry) continue;
            mask = (boundaries >> start) & (((uint32_t)1 << (count - 1)) - 1);
            for (i = entry->first; i < (size_t)entry->first + entry->count; ++i) {
                if ((pinyin_words[i].boundaries & mask) != mask) continue;
                words[start] = pinyin_words[i].rank;
                cuts[start] = pinyin_words[i].boundaries << start;
                parts[start] = (unsigned char)(parts[end] + 1);
                next[start] = (unsigned char)end;
                break;
            }
        }
    }
    if (parts[0] == 255) return;
    /* Prefer whole dictionary words, then longer words on equal-length paths. */
    *split = 0;
    for (start = 0; start < length; start = next[start]) {
        if (start) *split |= (uint32_t)1 << (start - 1);
        *split |= cuts[start];
    }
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

static const char *composed_word(const PinyinMatch *match, PinyinChoice *choice) {
    ImeView parts = {0};
    lookup_parts(match->key, match->length, match->boundaries, &parts, &choice->boundaries);
    if (!parts.total && (match->options->abbreviation || match->options->fuzzy)) {
        lookup_option_parts(match, &parts);
        choice->boundaries = option_boundaries(match->length);
        choice->options = match->options->fuzzy |
            (match->options->abbreviation ? PINYIN_LEARN_ABBREVIATION : 0);
    }
    return parts.candidates[0];
}

static void lookup(const char *preedit, size_t page, const PinyinOptions *options,
                   ImeView *view, PinyinChoice *choices) {
    static char display[PINYIN_PREEDIT_SIZE];
    char key[PINYIN_MAX_LETTERS + 1];
    uint32_t boundaries = 0;
    size_t length = 0, i;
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
    PinyinMatch match = {key, length, boundaries, options};
    view->page = page;
    uint32_t split = lookup_words(&match, true, view, choices);
    if (split && split != boundaries) {
        size_t used = 0;
        for (i = 0; i < length; ++i) {
            display[used++] = key[i];
            if (split & ((uint32_t)1 << i)) display[used++] = '\'';
        }
        display[used] = 0;
        view->preedit = display;
    }
    /* Offer whole words first, then shorter prefixes on syllable boundaries. */
    while (split) {
        size_t end = 32u - __builtin_clz(split);
        split &= ~((uint32_t)1 << (end - 1));
        key[end] = 0;
        PinyinMatch prefix = {key, end, split, options};
        lookup_words(&prefix, false, view, choices);
    }
    size_t last = view->total ? (view->total - 1) / NEDIT_IME_CANDIDATES : 0;
    if (page > last) lookup(preedit, last, options, view, choices);
}

void pinyin_lookup(const char *preedit, size_t page, const PinyinOptions *options, ImeView *view) {
    lookup(preedit, page, options, view, NULL);
}

void pinyin_language(PinyinState *state) {
    state->length = state->letters = state->page = state->selected = 0;
    state->suggestions = 0;
    state->preedit[0] = '\0';
    state->combined.phrase.key[0] = '\0';
}

void pinyin_reset(PinyinState *state) {
    pinyin_language(state);
    state->previous = 0;
    state->prediction = state->typography = false;
}

static void suggest(PinyinState *state, const char *text, size_t length, const char *phrase) {
    if (state->suggestions == NEDIT_IME_CANDIDATES || strncmp(phrase, text, length)) return;
    const char *tail = phrase + length;
    if (*tail && !promoted(state->next, state->suggestions, tail))
        state->next[state->suggestions++] = tail;
}

static void predict(PinyinState *state, const char *text, const char *key) {
    static const char *const pairs[] = {
        "你好", "你们", "你好吗", "你好世界", "您好", "我想", "我们", "我是", "我在",
        "我们一起", "我们可以", "他们", "她们", "谢谢你", "非常感谢", "非常好",
        "今天晚上", "今天下午", "明天见", "早上好", "晚上好", "生日快乐", "新年快乐",
        "中国人民", "中国人", "学习中文", "中文输入法", "拼音输入法", "计算机科学"
    };
    state->suggestions = 0;
    if (!state->prediction || state->length) return;
    size_t length = strlen(text);
    uint32_t last;
    if (length < 3 || decode_utf8((const uint8_t *)text + length - 3, 3, &last) != 3 ||
            !pinyin_han(last)) return;
    for (unsigned i = 0; i < pinyin_phrases.count; ++i)
        suggest(state, text, length, pinyin_phrases.items[i].text);
    for (unsigned i = pinyin_learning->count; i; --i)
        suggest(state, text, length, pinyin_learning->items[i - 1].phrase.text);
    for (size_t i = 0; i < sizeof(pairs) / sizeof(*pairs); ++i)
        suggest(state, text, length, pairs[i]);
    if (!key || state->suggestions == NEDIT_IME_CANDIDATES) return;

    /* Only visit spellings with this prefix; homophones must also match the text. */
    uint32_t ranks[NEDIT_IME_CANDIDATES];
    unsigned count = 0, limit = NEDIT_IME_CANDIDATES - state->suggestions;
    size_t letters = strlen(key);
    for (const PinyinKey *entry = find_key(key, true); entry < pinyin_keys + KEY_COUNT; ++entry) {
        if (strncmp(pinyin_strings + entry->key, key, letters)) break;
        for (size_t j = entry->first; j < entry->first + entry->count; ++j) {
            uint32_t rank = pinyin_words[j].rank;
            if (count == limit && rank >= ranks[count - 1]) break;
            const char *word = word_text(rank);
            if (strncmp(word, text, length) || !word[length] ||
                promoted(state->next, state->suggestions, word + length)) continue;
            unsigned at = 0;
            while (at < count && ranks[at] < rank) ++at;
            if (at < count && ranks[at] == rank) continue;
            if (count < limit) ++count;
            if (at + 1 < count)
                memmove(ranks + at + 1, ranks + at, (count - at - 1) * sizeof(*ranks));
            ranks[at] = rank;
        }
    }
    for (unsigned i = 0; i < count; ++i)
        state->next[state->suggestions++] = word_text(ranks[i]) + length;
}

void pinyin_view(PinyinState *state, const PinyinOptions *options, ImeView *view) {
    state->prediction = options->prediction;
    state->typography = options->typography;
    if (!state->prediction) state->suggestions = 0;
    if (state->suggestions) {
        *view = (ImeView){.preedit = "联想", .count = state->suggestions, .total = state->suggestions};
        memcpy(view->candidates, state->next, state->suggestions * sizeof(*state->next));
    } else lookup(state->preedit, state->page, options, view, state->choices);
    state->page = view->page;
    if (state->selected >= view->count) state->selected = 0;
    view->selected = state->selected;
}

static void accept(PinyinState *state, PinyinChoice choice, const char *text) {
    PinyinLearned word = {0};
    size_t used = 0;
    for (unsigned i = 0; i < choice.letters; ++i) {
        if (state->preedit[used] == '\'') ++used;
        word.phrase.key[i] = state->preedit[used++];
    }
    if (state->preedit[used] == '\'') ++used;
    state->length -= used;
    state->letters -= choice.letters;
    state->page = state->selected = 0;
    memmove(state->preedit, state->preedit + used, state->length + 1);

    PinyinLearned *combined = &state->combined;
    if (choice.personal) {
        combined->phrase.key[0] = 0;
        predict(state, text, word.phrase.key);
        return;
    }
    word.options = choice.options;
    word.boundaries = choice.boundaries;
    strcpy(word.phrase.text, text);
    pinyin_learn(&word);
    size_t letters = strlen(combined->phrase.key);
    if (!letters || letters + choice.letters > PINYIN_MAX_LETTERS) {
        if (state->length) *combined = word;
        else predict(state, word.phrase.text, word.phrase.key);
        return;
    }
    combined->options |= word.options;
    combined->boundaries |= (word.boundaries << letters) | ((uint32_t)1 << (letters - 1));
    strcpy(combined->phrase.key + letters, word.phrase.key);
    strcat(combined->phrase.text, word.phrase.text);
    if (!state->length) {
        pinyin_learn(combined);
        predict(state, combined->phrase.text, combined->phrase.key);
        combined->phrase.key[0] = 0;
    }
}

static const char *punctuation(uint32_t c) {
    switch (c) {
        case ',': return "，";
        case '.': return "。";
        case '?': return "？";
        case '!': return "！";
        case ';': return "；";
        case ':': return "：";
        default: return NULL;
    }
}

bool pinyin_english(PinyinState *state, uint32_t character, PinyinCommit commit, void *context) {
    bool space = pinyin_space(state->previous, character);
    char text[] = {' ', (char)character, 0};
    if (!space || commit(context, text, 2)) state->previous = character;
    return space;
}

static bool insert_text(PinyinState *state, const char *text, uint32_t suffix,
                        PinyinCommit commit, void *context) {
    size_t length = strlen(text);
    if (!state->typography) return commit(context, text, length);
    char buffer[PINYIN_COMMIT_BYTES + 1];
    size_t used = 0;
    uint32_t previous = state->previous;
    bool plain = !strpbrk(text, "_/\\@#=$%{}()[]<>`&|*+^~");
    for (size_t i = 0; i < length;) {
        uint32_t c;
        int n = decode_utf8((const uint8_t *)text + i, length - i, &c);
        if (n <= 0) return false;
        if (plain && pinyin_space(previous, c)) buffer[used++] = ' ';
        const char *symbol = plain && pinyin_han(previous) &&
            (i + 1 == length || (unsigned char)text[i + 1] >= 128) ? punctuation(c) : NULL;
        memcpy(buffer + used, symbol ? symbol : text + i, symbol ? 3 : (size_t)n);
        used += symbol ? 3 : (size_t)n;
        previous = c;
        i += n;
    }
    if (suffix) {
        if (plain && pinyin_han(previous)) {
            memcpy(buffer + used, punctuation(suffix), 3);
            used += 3;
        } else buffer[used++] = (char)suffix;
        previous = 0;
    }
    buffer[used] = 0;
    if (!commit(context, buffer, used)) return false;
    state->previous = previous;
    return true;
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
            state->suggestions = 0;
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
    const char *mark = state->typography && event.action == PINYIN_ACTION_TEXT ?
        punctuation(event.character) : NULL;
    if (!state->length) {
        if (state->suggestions && event.action == PINYIN_ACTION_EXIT) {
            pinyin_language(state);
            return PINYIN_CONSUMED;
        }
        if (mark && pinyin_han(state->previous)) {
            if (commit(context, mark, 3)) pinyin_reset(state);
            return PINYIN_CONSUMED;
        }
        if (!state->suggestions || event.action == PINYIN_ACTION_COMMAND ||
            event.action == PINYIN_ACTION_BACKSPACE ||
            (event.action == PINYIN_ACTION_TEXT && event.character != ' ' &&
             (event.character < '1' || event.character >= '1' + view->count))) {
            if (event.action != PINYIN_ACTION_NONE) pinyin_reset(state);
            return PINYIN_FORWARD;
        }
    }
    if (event.action == PINYIN_ACTION_EXIT) {
        pinyin_reset(state);
    } else if (event.action == PINYIN_ACTION_BACKSPACE) {
        if (state->preedit[--state->length] != '\'') --state->letters;
        if (!state->length) state->combined.phrase.key[0] = 0;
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
            (mark && state->length && view->count &&
             state->choices[state->selected].letters == state->letters) ||
            (event.action == PINYIN_ACTION_TEXT && event.character == ' '))
            choice = state->selected;
        else if (event.action == PINYIN_ACTION_TEXT &&
                 event.character >= '1' && event.character <= '5')
            choice = (unsigned)(event.character - '1');
        else if (event.action == PINYIN_ACTION_COMMAND) {
            choice = state->selected;
            forward = true;
        }
        if (choice < view->count &&
            insert_text(state, view->candidates[choice], mark ? event.character : 0, commit, context)) {
            if (state->suggestions) {
                state->selected = 0;
                predict(state, view->candidates[choice], NULL);
            } else {
                if (forward || mark) state->prediction = false;
                accept(state, state->choices[choice], view->candidates[choice]);
                if (!state->length && forward) {
                    pinyin_reset(state);
                    return PINYIN_FORWARD;
                }
            }
        }
    }
    return PINYIN_CONSUMED;
}

int pinyin_run(ImeHost *host, const PinyinOptions *options) {
    PinyinState state;
    ImeView view;
    if (!host || host->abi != NEDIT_IME_ABI || host->size < sizeof(*host) ||
        !host->read || !host->commit || !host->forward || !host->draw) return -1;
    PinyinEditor *editor = host->size == sizeof(PinyinEditor) ? (PinyinEditor *)host : NULL;
    if (editor) editor->typography = options->typography;
    pinyin_reset(&state);
    for (;;) {
        InputEvent event;
        PinyinEvent input;
        PinyinResult result;
        pinyin_view(&state, options, &view);
        host->draw(host->context, &view);
        event = host->read(host->context);
        if (event.action == INPUT_MODIFIERS || event.action == INPUT_CAPS_LOCK ||
            event.action == INPUT_WIDTH) {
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
        if (editor && options->typography && !state.length)
            state.previous = editor->previous(host->context);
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
