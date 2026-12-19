#include "engine.h"
#include "system.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int pinyin_module_main(int argc, char **argv);

static bool startup, allow_help;
static unsigned help_count;
static const PinyinOptions defaults = {0};
static char root[] = "/tmp/nedit-pinyin-XXXXXX";
static PinyinOptions configured;
static bool config_open;
static unsigned config_opens;

bool nl_isstartup(void) {
    return startup;
}

int pinyin_system_request(PinyinSystemRequest *request) {
    (void)request;
    abort();
}

PinyinLearning *pinyin_system_learning(void) {
    return NULL;
}

bool pinyin_system_retained(void) {
    return false;
}

void pinyin_module_exit(int status) {
    (void)status;
    abort();
}

static void require(bool ok, const char *name) {
    if (!ok) {
        fprintf(stderr, "FAIL %s\n", name);
        exit(1);
    }
}

static unsigned native_writes;
static enum { NO_FAULT, FAIL_OPEN, FAIL_WRITE, FAIL_CLOSE, FAIL_INSTALL, FAIL_ROLLBACK } fault;

int resident_open(const char *path, int flags, int mode) {
    require(pinyin_learning->resident, "editor does not use resident I/O");
    if (fault == FAIL_OPEN) return -1;
    return open(path, flags, mode);
}

int resident_write(int fd, const void *data, unsigned size) {
    ++native_writes;
    if (fault == FAIL_WRITE && native_writes == 2) return -1;
    return write(fd, data, size > 17 ? 17 : size);
}

int resident_close(int fd) {
    int result = close(fd);
    return fault == FAIL_CLOSE ? -1 : result;
}

int resident_remove(const char *path) {
    return unlink(path);
}

int resident_rename(const char *from, const char *to) {
    if (!access(to, F_OK)) return -1;
    if (!strcmp(to, pinyin_learning->path)) {
        if (fault == FAIL_ROLLBACK) return -1;
        if (fault == FAIL_INSTALL) {
            fault = NO_FAULT;
            return -1;
        }
    }
    return rename(from, to);
}

const char *get_documents_dir(void) {
    return root;
}

void cfg_open_file(const char *path) {
    require(!config_open && !strncmp(path, root, strlen(root)) &&
        !strcmp(path + strlen(root), "/ndless/nkits/nconfig.cfg"),
        "module configuration path");
    config_open = true;
    ++config_opens;
}

char *cfg_get(const char *key) {
    unsigned i;
    require(config_open, "configuration read while open");
    if (!strcmp(key, PINYIN_ABBREVIATION_KEY))
        return configured.abbreviation ? "1" : NULL;
    if (!strcmp(key, PINYIN_PREDICTION_KEY)) return configured.prediction ? "1" : NULL;
    if (!strcmp(key, PINYIN_TYPOGRAPHY_KEY)) return configured.typography ? "1" : NULL;
    for (i = 0; i < PINYIN_FUZZY_COUNT; ++i)
        if (!strcmp(key, pinyin_fuzzy_pairs[i].key))
            return configured.fuzzy & pinyin_fuzzy_pairs[i].flag ? "1" : NULL;
    return NULL;
}

void cfg_close(void) {
    require(config_open, "configuration close while open");
    config_open = false;
}

int show_msgbox(const char *title, const char *message) {
    (void)title;
    require(allow_help, "valid module call reached standalone help");
    require(strstr(message, "nEdit") && strstr(message, "nConfig") &&
            strstr(message, "documents root"), "shared module help");
    ++help_count;
    return 0;
}

static bool candidate(const char *key, const char *text, const PinyinOptions *options) {
    ImeView view;
    size_t page = 0;
    do {
        unsigned i;
        pinyin_lookup(key, page, options, &view);
        for (i = 0; i < view.count; ++i)
            if (!strcmp(view.candidates[i], text)) return true;
        ++page;
    } while (page * NEDIT_IME_CANDIDATES < view.total);
    return false;
}

static void test_dictionary(void) {
    ImeView first, second, last;
    static const char *const words[][2] = {
        {"ni", "你"}, {"hao", "好"}, {"nihao", "你好"},
        {"zhongguo", "中国"}, {"zhongwen", "中文"},
        {"shurufa", "输入法"}, {"jisuanji", "计算机"},
        {"tianqi", "天气"}, {"xiexie", "谢谢"},
        {"nv", "女"}, {"lve", "略"}, {"lvyou", "旅游"},
        {"xi'an", "西安"}, {"ni'hao", "你好"}, {"NIHAO", "你好"},
        {"nihaoshijie", "你好世界"}, {"nihaonihaonihao", "你好你好你好"}
    };
    size_t i;
    for (i = 0; i < sizeof(words) / sizeof(*words); ++i)
        require(candidate(words[i][0], words[i][1], &defaults), words[i][0]);
    require(candidate("xian", "先", &defaults), "joined single syllable");
    require(!candidate("xi'an", "先", &defaults), "apostrophe requires syllable boundary");
    require(!candidate("x'ian", "西安", &defaults), "apostrophe not discarded");
    require(!candidate("'ni", "你", &defaults), "leading apostrophe");
    require(!candidate("ni'", "你", &defaults), "trailing apostrophe");
    require(!candidate("ni''hao", "你好", &defaults), "double apostrophe");
    pinyin_lookup("ni", 0, &defaults, &first);
    pinyin_lookup("ni", 1, &defaults, &second);
    require(first.total > 5 && first.count == 5 && second.count >= 2, "candidate pages");
    require(second.page == 1 && second.total == first.total, "page metadata");
    require(strcmp(first.candidates[0], second.candidates[0]) != 0, "page content");
    pinyin_lookup("ni", (size_t)-1, &defaults, &last);
    require(last.page == (first.total - 1) / 5 && last.count > 0, "last page clamp");
    require(!strcmp(first.candidates[0], "你"), "source frequency ranking");
    pinyin_lookup("zzzzzz", 0, &defaults, &last);
    require(last.count == 0 && last.total == 0, "unknown syllables");
    pinyin_lookup("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", 0, &defaults, &last);
    require(last.count == 0, "lookup length limit");
}

static void test_personal(void) {
    ImeView view;
    PinyinOptions fuzzy = {.fuzzy = PINYIN_FUZZY_N_L};
    pinyin_lookup("ni", 0, &fuzzy, &view);
    size_t original = view.total;
    require(!pinyin_phrase_add(&pinyin_phrases, (PinyinPhrase){"a!", "text"}) &&
        !pinyin_phrase_add(&pinyin_phrases, (PinyinPhrase){"b", "x\ny"}) &&
        !pinyin_phrase_add(&pinyin_phrases, (PinyinPhrase){"c", "\xc0\xaf"}),
        "invalid personal phrase");
    const char *words[] = {"你", "里", "nKits", "一", "二", "三", "四", "五"};
    for (unsigned i = 0; i < sizeof(words) / sizeof(*words); ++i) {
        PinyinPhrase phrase = {"Ni", ""};
        strcpy(phrase.text, words[i]);
        require(pinyin_phrase_add(&pinyin_phrases, phrase), "add personal phrase");
    }
    require(pinyin_phrase_add(&pinyin_phrases, (PinyinPhrase){"ni", "你"}), "pin existing phrase");
    size_t seen = 0, ni = 0, li = 0;
    for (size_t page = 0; ; ++page) {
        pinyin_lookup("NI", page, &fuzzy, &view);
        require(view.total == original + 6 && page == view.page, "personal page totals");
        if (!page) require(!strcmp(view.candidates[0], "你") && !strcmp(view.candidates[1], "五"),
            "personal order");
        for (unsigned i = 0; i < view.count; ++i) {
            ni += !strcmp(view.candidates[i], "你");
            li += !strcmp(view.candidates[i], "里");
        }
        seen += view.count;
        if (seen >= view.total) break;
        require(view.count == NEDIT_IME_CANDIDATES, "no holes");
    }
    require(seen == view.total && ni == 1 && li == 1, "deduplicate exact and fuzzy matches");
    pinyin_phrase_remove(&pinyin_phrases, 0);
    pinyin_lookup("ni", 0, &fuzzy, &view);
    require(!strcmp(view.candidates[0], "五") && view.total == original + 6, "live ranking");
    pinyin_phrases.count = 0;
    pinyin_lookup("ni", 0, &fuzzy, &view);
    require(!strcmp(view.candidates[0], "你") && view.total == original, "restore built-in order");
    require(pinyin_phrase_add(&pinyin_phrases, (PinyinPhrase){"zzzzzz", "个人词库"}), "add alias");
    pinyin_lookup("zzzzzz", (size_t)-1, &defaults, &view);
    require(view.total == 1 && !view.page && !strcmp(view.candidates[0], "个人词库"), "personal alias");
    require(pinyin_phrase_add(&pinyin_phrases, (PinyinPhrase){"nihaonihaonihao", "自定义"}),
        "add phrase beside a composed candidate");
    pinyin_lookup("nihaonihaonihao", 0, &defaults, &view);
    require(!strcmp(view.candidates[0], "自定义") && !strcmp(view.candidates[1], "你好你好你好") &&
        candidate("nihaonihaonihao", "你好", &defaults), "personal, composed and prefix candidates");
    pinyin_phrases.count = 0;
}

static int compare_text(const void *a, const void *b) {
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static void test_matching(void) {
    PinyinOptions options = {.abbreviation = true};
    ImeView first, view, last;
    const char **seen;
    size_t i, page, count = 0, boy = (size_t)-1, hello = (size_t)-1;
    static const char *const abbreviated[] = {
        "nh", "nih", "nhao", "n'h", "ni'h", "n'hao"
    };
    static const struct {
        uint32_t flag;
        const char *first, *second, *a, *b;
    } fuzzy[] = {
        {PINYIN_FUZZY_Z_ZH, "zi", "zhi", "之", "字"},
        {PINYIN_FUZZY_C_CH, "ci", "chi", "吃", "词"},
        {PINYIN_FUZZY_S_SH, "si", "shi", "是", "四"},
        {PINYIN_FUZZY_N_L, "ni", "li", "里", "你"},
        {PINYIN_FUZZY_F_H, "fa", "ha", "哈", "发"},
        {PINYIN_FUZZY_AN_ANG, "ban", "bang", "帮", "班"},
        {PINYIN_FUZZY_EN_ENG, "zhen", "zheng", "争", "真"},
        {PINYIN_FUZZY_IN_ING, "jin", "jing", "京", "金"}
    };
    for (i = 0; i < sizeof(abbreviated) / sizeof(*abbreviated); ++i) {
        require(!candidate(abbreviated[i], "你好", &defaults), "abbreviation disabled");
        require(candidate(abbreviated[i], "你好", &options), abbreviated[i]);
    }
    require(candidate("zg", "中国", &options) &&
        candidate("jsj", "计算机", &options), "phrase initials");
    require(candidate("zhg", "中国", &options) &&
        candidate("zhong'g", "中国", &options), "digraph initials and mixed full syllables");
    require(!candidate("zhong'g", "中国", &defaults), "mixed initials disabled");
    require(!candidate("z'hong'g", "中国", &options) &&
        !candidate("n'ihao", "你好", &options) &&
        !candidate("x'ian", "西安", &options), "abbreviation respects explicit boundaries");
    require(candidate("xi'an", "西安", &options) &&
        !candidate("xi'an", "先", &options), "full syllable boundaries with abbreviation");
    for (i = 0; i < sizeof(fuzzy) / sizeof(*fuzzy); ++i) {
        options = (PinyinOptions){.fuzzy = fuzzy[i].flag};
        require(!candidate(fuzzy[i].first, fuzzy[i].a, &defaults) &&
            !candidate(fuzzy[i].second, fuzzy[i].b, &defaults), "fuzzy disabled");
        require(candidate(fuzzy[i].first, fuzzy[i].a, &options), fuzzy[i].first);
        require(candidate(fuzzy[i].second, fuzzy[i].b, &options), fuzzy[i].second);
    }
    options = (PinyinOptions){.fuzzy = PINYIN_FUZZY_Z_ZH | PINYIN_FUZZY_AN_ANG};
    require(candidate("zan", "张", &options) &&
        candidate("zhang", "赞", &options), "initial and final fuzzy compose bidirectionally");
    options = (PinyinOptions){.fuzzy = PINYIN_FUZZY_AN_ANG};
    require(candidate("lian", "良", &options) && candidate("liang", "连", &options),
        "fuzzy finals preserve medial vowels");
    require(!candidate("ba'n", "帮", &options), "fuzzy cannot cross explicit boundary");
    options = (PinyinOptions){.abbreviation = true, .fuzzy = PINYIN_FUZZY_N_L | PINYIN_FUZZY_AN_ANG};
    require(candidate("lh", "你好", &options), "fuzzy abbreviated initials");
    require(candidate("j'suang'j", "计算机", &options), "fuzzy final with mixed initials");
    require(candidate("nihao'j'suang'j", "你好计算机", &options),
        "multiword composition with matching options");
    pinyin_lookup("v'v", 0, &options, &view);
    require(!view.total && !view.count, "unmatched optional input");
    pinyin_lookup("nh!", 0, &options, &view);
    require(!view.total && !view.count, "optional lookup rejects invalid characters");
    pinyin_lookup("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", 0, &options, &view);
    require(!view.total && !view.count, "optional lookup preserves letter limit");

    options = (PinyinOptions){.fuzzy = PINYIN_FUZZY_Z_ZH};
    pinyin_lookup("zi", 0, &defaults, &first);
    {
        const char *previous = NULL;
        size_t exact = 0, copies = 0;
        for (page = 0; page * NEDIT_IME_CANDIDATES < first.total; ++page) {
            pinyin_lookup("zi", page, &defaults, &view);
            for (i = 0; i < view.count; ++i) {
                const char *text = view.candidates[i];
                if (previous && !strcmp(previous, text)) continue;
                pinyin_lookup("zi", exact / NEDIT_IME_CANDIDATES, &options, &last);
                require(!strcmp(text, last.candidates[exact % NEDIT_IME_CANDIDATES]),
                    "exact candidates precede higher-frequency fuzzy matches");
                previous = text;
                ++exact;
            }
        }
        require(candidate("zi", "之", &options), "higher-frequency fuzzy result retained");
        pinyin_lookup("zi", 0, &options, &first);
        for (page = 0; page * NEDIT_IME_CANDIDATES < first.total; ++page) {
            pinyin_lookup("zi", page, &options, &view);
            for (i = 0; i < view.count; ++i)
                if (!strcmp(view.candidates[i], "字")) ++copies;
        }
        require(copies == 1, "exact and indexed matches deduplicated");
    }
    options = (PinyinOptions){.abbreviation = true};
    pinyin_lookup("nh", 0, &options, &first);
    require(first.total > NEDIT_IME_CANDIDATES, "abbreviated later pages");
    seen = malloc(first.total * sizeof(*seen));
    require(seen != NULL, "candidate collection allocation");
    for (page = 0; page * NEDIT_IME_CANDIDATES < first.total; ++page) {
        pinyin_lookup("nh", page, &options, &view);
        require(view.page == page && view.total == first.total, "optional page metadata");
        for (i = 0; i < view.count; ++i) {
            seen[count] = view.candidates[i];
            if (!strcmp(seen[count], "男孩")) boy = count;
            if (!strcmp(seen[count], "你好")) hello = count;
            ++count;
        }
    }
    require(count == first.total && boy < hello && hello < count, "extension frequency ranking");
    pinyin_lookup("nh", (size_t)-1, &options, &last);
    require(last.page == (first.total - 1) / NEDIT_IME_CANDIDATES &&
        last.count && !strcmp(last.candidates[last.count - 1], seen[count - 1]),
        "optional final page clamp");
    qsort(seen, count, sizeof(*seen), compare_text);
    for (i = 1; i < count; ++i)
        require(strcmp(seen[i - 1], seen[i]) != 0, "optional candidates deduplicated");
    free(seen);
}

typedef struct {
    InputEvent events[256];
    size_t count, next;
    char text[1024], preedit[PINYIN_PREEDIT_SIZE], order[1024];
    size_t length, order_length;
    unsigned commits, failures, forwards, draws;
    InputAction forwarded[32];
    uint32_t forwarded_characters[32];
    bool close;
    size_t page;
    unsigned selected;
    PinyinOptions options;
} Fixture;

static void action(Fixture *f, InputAction value) {
    require(f->count < sizeof(f->events) / sizeof(*f->events), "event capacity");
    f->events[f->count++] = (InputEvent){value, 0};
}

static void type(Fixture *f, const char *text) {
    while (*text) {
        action(f, INPUT_CHARACTER);
        f->events[f->count - 1].character = (unsigned char)*text++;
    }
}

static void order(Fixture *f, char value) {
    require(f->order_length + 1 < sizeof(f->order), "order capacity");
    f->order[f->order_length++] = value;
    f->order[f->order_length] = '\0';
}

static InputEvent read_event(void *context) {
    Fixture *f = context;
    require(f->next < f->count, "event stream exhausted");
    order(f, 'R');
    return f->events[f->next++];
}

static bool commit_text(void *context, const char *text, size_t length) {
    Fixture *f = context;
    order(f, 'C');
    ++f->commits;
    if (f->failures) {
        --f->failures;
        return false;
    }
    require(f->length + length < sizeof(f->text), "commit capacity");
    memcpy(f->text + f->length, text, length);
    f->length += length;
    f->text[f->length] = '\0';
    return true;
}

static bool forward_event(void *context, InputEvent event) {
    Fixture *f = context;
    order(f, 'F');
    require(f->forwards < sizeof(f->forwarded) / sizeof(*f->forwarded), "forward capacity");
    f->forwarded_characters[f->forwards] = event.character;
    f->forwarded[f->forwards++] = event.action;
    return !f->close;
}

static void draw(void *context, const ImeView *view) {
    Fixture *f = context;
    order(f, 'D');
    ++f->draws;
    require(strlen(view->preedit) < sizeof(f->preedit), "preedit capacity");
    strcpy(f->preedit, view->preedit);
    require(!view->count || view->selected < view->count, "selected candidate bounds");
    f->page = view->page;
    f->selected = view->selected;
}

static ImeHost host(Fixture *f) {
    ImeHost result = {NEDIT_IME_ABI, sizeof(ImeHost), f,
        read_event, commit_text, forward_event, draw};
    return result;
}

static int run(Fixture *f) {
    ImeHost h = host(f);
    return pinyin_run(&h, &f->options);
}

static PinyinResult step(PinyinState *state, PinyinAction value, uint32_t character, Fixture *f) {
    ImeView view;
    pinyin_view(state, &f->options, &view);
    return pinyin_step(state, &view, (PinyinEvent){value, character}, commit_text, f);
}

static void type_state(PinyinState *state, const char *text, Fixture *f) {
    while (*text)
        require(step(state, PINYIN_ACTION_TEXT, (unsigned char)*text++, f) == PINYIN_CONSUMED,
            "letters consumed");
}

static void test_forwarding(void) {
    Fixture f = {0};
    f.close = true;
    action(&f, INPUT_SAVE);
    f.events[0].character = 0x4f60;
    require(run(&f) == 0 && f.forwards == 1 && f.forwarded[0] == INPUT_SAVE &&
        f.forwarded_characters[0] == 0x4f60 && !strcmp(f.order, "DRF"),
        "forward preserves command event and stops before drawing");
    memset(&f, 0, sizeof(f));
    f.close = true;
    action(&f, INPUT_CHARACTER);
    f.events[0].character = 0x597d;
    require(run(&f) == 0 && f.forwards == 1 && f.forwarded[0] == INPUT_CHARACTER &&
        f.forwarded_characters[0] == 0x597d && !strcmp(f.order, "DRF"),
        "forward preserves nonletter character event");
}

static void test_composition(void) {
    Fixture f = {0};
    ImeView view;
    type(&f, "nihao ");
    action(&f, INPUT_IME_NEXT);
    require(run(&f) == 1 && !strcmp(f.text, "你好"), "space commits phrase UTF8");
    require(!strcmp(f.preedit, "") && f.forwards == 0, "commit clears composition");
    require(strstr(f.order, "RCDR") != NULL, "commit before next draw/read");

    memset(&f, 0, sizeof(f));
    type(&f, "zhongguo");
    action(&f, INPUT_NEWLINE);
    action(&f, INPUT_IME_NEXT);
    require(run(&f) == 1 && !strcmp(f.text, "中国"), "enter chooses");

    memset(&f, 0, sizeof(f));
    type(&f, "xi'an ");
    action(&f, INPUT_IME_NEXT);
    require(run(&f) == 1 && !strcmp(f.text, "西安"), "apostrophe composition");

    memset(&f, 0, sizeof(f));
    type(&f, "nv ");
    action(&f, INPUT_IME_NEXT);
    require(run(&f) == 1 && !strcmp(f.text, "女"), "umlaut composition");

    {
        unsigned i;
        for (i = 0; i < 5; ++i) {
            pinyin_learning->count = 0;
            pinyin_lookup("hao", 0, &defaults, &view);
            require(view.count >= 5, "numeric candidates available");
            memset(&f, 0, sizeof(f));
            type(&f, "hao");
            action(&f, INPUT_CHARACTER);
            f.events[f.count - 1].character = '1' + i;
            action(&f, INPUT_IME_NEXT);
            require(run(&f) == 1 && !strcmp(f.text, view.candidates[i]), "number chooses");
        }
        pinyin_learning->count = 0;
    }

    memset(&f, 0, sizeof(f));
    pinyin_lookup("ni", 1, &defaults, &view);
    type(&f, "ni");
    action(&f, INPUT_RIGHT);
    action(&f, INPUT_DOWN);
    type(&f, " ");
    action(&f, INPUT_IME_NEXT);
    require(run(&f) == 1 && !strcmp(f.text, view.candidates[1]), "page and selection arrows");

    memset(&f, 0, sizeof(f));
    pinyin_lookup("ni", 0, &defaults, &view);
    type(&f, "ni");
    action(&f, INPUT_PAGE_DOWN);
    action(&f, INPUT_PAGE_UP);
    action(&f, INPUT_DOWN);
    action(&f, INPUT_UP);
    type(&f, "1");
    action(&f, INPUT_IME_NEXT);
    require(run(&f) == 1 && !strcmp(f.text, view.candidates[0]), "reverse page/select");

    memset(&f, 0, sizeof(f));
    type(&f, "nihaox");
    action(&f, INPUT_BACKSPACE);
    type(&f, "1");
    action(&f, INPUT_IME_NEXT);
    require(run(&f) == 1 && !strcmp(f.text, "你好"), "backspace edits preedit");

    memset(&f, 0, sizeof(f));
    type(&f, "ni'");
    action(&f, INPUT_BACKSPACE);
    type(&f, "1");
    action(&f, INPUT_IME_NEXT);
    require(run(&f) == 1 && !strcmp(f.text, view.candidates[0]),
        "backspace separator restores the previous preference");

    memset(&f, 0, sizeof(f));
    f.failures = 1;
    type(&f, "nihao  ");
    action(&f, INPUT_IME_NEXT);
    require(run(&f) == 1 && !strcmp(f.text, "你好") && f.commits == 2,
        "failed insertion retains preedit");

    {
        static const InputAction commands[] = {
            INPUT_SAVE, INPUT_SAVE_AS, INPUT_MENU, INPUT_SETTINGS,
            INPUT_REOPEN_ENCODING, INPUT_SAVE_ENCODING, INPUT_NEW,
            INPUT_OPEN, INPUT_RELOAD, INPUT_GOTO, INPUT_DELETE, INPUT_TAB
        };
        size_t i;
        for (i = 0; i < sizeof(commands) / sizeof(*commands); ++i) {
            memset(&f, 0, sizeof(f));
            f.close = true;
            type(&f, "nihao");
            action(&f, commands[i]);
            require(run(&f) == 0 && !strcmp(f.text, "你好") && f.forwards == 1,
                "command commits composition before closing");
            require(f.forwarded[0] == commands[i] && strstr(f.order, "RCF") != NULL,
                "commit then forward command order");
        }
        memset(&f, 0, sizeof(f));
        type(&f, "zzzzzz");
        for (i = 0; i < sizeof(commands) / sizeof(*commands); ++i) action(&f, commands[i]);
        action(&f, INPUT_IME_NEXT);
        require(run(&f) == 1 && !f.commits && !f.forwards && !f.text[0],
            "unmatched preedit blocks editor commands");
    }

    memset(&f, 0, sizeof(f));
    type(&f, "nihao");
    action(&f, INPUT_SAVE);
    action(&f, INPUT_IME_NEXT);
    require(run(&f) == 1 && !strcmp(f.text, "你好") && f.forwards == 1 &&
        f.forwarded[0] == INPUT_SAVE, "save continues after composition commit");

    memset(&f, 0, sizeof(f));
    f.failures = 1;
    type(&f, "nihao");
    action(&f, INPUT_SAVE);
    action(&f, INPUT_IME_NEXT);
    require(run(&f) == 1 && f.commits == 1 && !f.forwards && !f.text[0],
        "failed command commit does not forward");

    memset(&f, 0, sizeof(f));
    f.failures = 1;
    f.close = true;
    type(&f, "nihao");
    action(&f, INPUT_SAVE);
    action(&f, INPUT_SAVE);
    require(run(&f) == 0 && f.commits == 2 && f.forwards == 1 && !strcmp(f.text, "你好"),
        "failed save retains preedit for retry");

    memset(&f, 0, sizeof(f));
    f.close = true;
    type(&f, "nihaox");
    action(&f, INPUT_SAVE);
    action(&f, INPUT_BACKSPACE);
    action(&f, INPUT_SAVE);
    require(run(&f) == 0 && f.commits == 1 && f.forwards == 1 && !strcmp(f.text, "你好"),
        "unmatched preedit remains editable before command");

    memset(&f, 0, sizeof(f));
    type(&f, "nihao");
    action(&f, INPUT_IME_NEXT);
    require(run(&f) == 1 && !f.text[0] && !f.preedit[0], "Flag cancels without commit");

    memset(&f, 0, sizeof(f));
    type(&f, "ni");
    action(&f, INPUT_MODIFIERS);
    action(&f, INPUT_CAPS_LOCK);
    action(&f, INPUT_WIDTH);
    type(&f, "hao ");
    action(&f, INPUT_IME_NEXT);
    require(run(&f) == 1 && f.forwards == 3 && f.forwarded[2] == INPUT_WIDTH &&
        f.commits == 1 && !strcmp(f.text, "你好"), "modifiers and width preserve composition");

    memset(&f, 0, sizeof(f));
    type(&f, "nihao");
    action(&f, INPUT_EXIT);
    type(&f, "hao ");
    action(&f, INPUT_IME_NEXT);
    require(run(&f) == 1 && !strcmp(f.text, "好") && !f.forwards, "Esc clears only preedit");

    memset(&f, 0, sizeof(f));
    action(&f, INPUT_LEFT);
    action(&f, INPUT_BACKSPACE);
    action(&f, INPUT_SAVE);
    type(&f, "!");
    action(&f, INPUT_NEWLINE);
    action(&f, INPUT_IME_NEXT);
    require(run(&f) == 1 && f.forwards == 5, "ordinary keys forwarded when empty");
    require(f.forwarded[0] == INPUT_LEFT && f.forwarded[1] == INPUT_BACKSPACE &&
        f.forwarded[2] == INPUT_SAVE && f.forwarded[3] == INPUT_CHARACTER &&
        f.forwarded[4] == INPUT_NEWLINE, "forward action order");

    memset(&f, 0, sizeof(f));
    f.close = true;
    action(&f, INPUT_EXIT);
    require(run(&f) == 0 && f.forwards == 1, "empty Esc forwards close");
}

static void test_state(void) {
    Fixture f = {0};
    PinyinState state, saved;
    ImeView view;
    const char *chosen;
    static const PinyinAction ordinary[] = {
        PINYIN_ACTION_NONE, PINYIN_ACTION_EXIT, PINYIN_ACTION_BACKSPACE,
        PINYIN_ACTION_LEFT, PINYIN_ACTION_RIGHT, PINYIN_ACTION_UP,
        PINYIN_ACTION_DOWN, PINYIN_ACTION_NEWLINE, PINYIN_ACTION_COMMAND
    };
    size_t i;
    pinyin_reset(&state);
    for (i = 0; i < sizeof(ordinary) / sizeof(*ordinary); ++i)
        require(step(&state, ordinary[i], 0, &f) == PINYIN_FORWARD, "idle action forwards");
    require(step(&state, PINYIN_ACTION_TEXT, '\'', &f) == PINYIN_FORWARD &&
        step(&state, PINYIN_ACTION_TEXT, '5', &f) == PINYIN_FORWARD &&
        step(&state, PINYIN_ACTION_TEXT, 0x4f60, &f) == PINYIN_FORWARD,
        "idle nonletters forward");
    type_state(&state, "NI", &f);
    pinyin_view(&state, &defaults, &view);
    require(!strcmp(state.preedit, "ni") && state.length == 2 && state.letters == 2 &&
        view.preedit == state.preedit && view.count == 5, "state view lowercases letters");
    require(step(&state, PINYIN_ACTION_RIGHT, 0, &f) == PINYIN_CONSUMED &&
        step(&state, PINYIN_ACTION_DOWN, 0, &f) == PINYIN_CONSUMED,
        "state navigation consumed");
    pinyin_view(&state, &defaults, &view);
    require(state.page == 1 && state.selected == 1 && view.selected == 1,
        "state page and selection");
    chosen = view.candidates[view.selected];
    saved = state;
    f.failures = 2;
    require(pinyin_step(&state, &view, (PinyinEvent){PINYIN_ACTION_COMMAND, 0},
        commit_text, &f) == PINYIN_CONSUMED, "failed command consumed");
    require(step(&state, PINYIN_ACTION_TEXT, ' ', &f) == PINYIN_CONSUMED,
        "failed selection consumed");
    require(!strcmp(state.preedit, saved.preedit) && state.length == saved.length &&
        state.letters == saved.letters && state.page == saved.page &&
        state.selected == saved.selected && !f.text[0] && f.commits == 2 &&
        !f.forwards && !f.draws && !f.next, "failure retains complete state without host IO");
    require(step(&state, PINYIN_ACTION_COMMAND, 0, &f) == PINYIN_FORWARD &&
        !strcmp(f.text, chosen) && f.commits == 3 && !f.forwards,
        "command retry commits selected candidate synchronously");
    require(!state.preedit[0] && !state.length && !state.letters &&
        !state.page && !state.selected, "successful command resets state");

    memset(&f, 0, sizeof(f));
    type_state(&state, "ni", &f);
    require(step(&state, PINYIN_ACTION_TEXT, '!', &f) == PINYIN_CONSUMED &&
        step(&state, PINYIN_ACTION_TEXT, 0x4f60, &f) == PINYIN_CONSUMED &&
        step(&state, PINYIN_ACTION_NONE, 0, &f) == PINYIN_CONSUMED &&
        !strcmp(state.preedit, "ni") && !f.commits, "composition consumes punctuation and none");
    step(&state, PINYIN_ACTION_RIGHT, 0, &f);
    step(&state, PINYIN_ACTION_DOWN, 0, &f);
    require(step(&state, PINYIN_ACTION_EXIT, 0, &f) == PINYIN_CONSUMED &&
        !state.preedit[0] && !state.length && !state.letters && !state.page &&
        !state.selected && !f.commits, "Esc cancels paged selection");
    require(step(&state, PINYIN_ACTION_EXIT, 0, &f) == PINYIN_FORWARD, "idle Esc forwards");
    type_state(&state, "hao", &f);
    step(&state, PINYIN_ACTION_DOWN, 0, &f);
    require(step(&state, PINYIN_ACTION_NEXT, 0, &f) == PINYIN_NEXT &&
        !state.preedit[0] && !state.length && !state.letters && !state.page &&
        !state.selected && !f.commits, "switch cancels without commit");
    require(step(&state, PINYIN_ACTION_NEXT, 0, &f) == PINYIN_NEXT,
        "idle switch does not forward");
}

static void test_navigation(void) {
    Fixture f = {0};
    PinyinState state;
    ImeView view;
    size_t last;
    unsigned selected;
    pinyin_reset(&state);
    type_state(&state, "ni", &f);
    step(&state, PINYIN_ACTION_LEFT, 0, &f);
    step(&state, PINYIN_ACTION_UP, 0, &f);
    require(!state.page && !state.selected, "first page does not wrap");
    step(&state, PINYIN_ACTION_RIGHT, 0, &f);
    step(&state, PINYIN_ACTION_UP, 0, &f);
    require(!state.page && state.selected == NEDIT_IME_CANDIDATES - 1,
        "up crosses to previous page last candidate");
    step(&state, PINYIN_ACTION_DOWN, 0, &f);
    require(state.page == 1 && !state.selected, "down crosses to next page");
    state.page = (size_t)-1;
    state.selected = NEDIT_IME_CANDIDATES;
    pinyin_view(&state, &defaults, &view);
    last = (view.total - 1) / NEDIT_IME_CANDIDATES;
    require(state.page == last && view.page == last && !state.selected &&
        !view.selected, "view clamps page and selection");
    step(&state, PINYIN_ACTION_RIGHT, 0, &f);
    require(state.page == last && !state.selected, "last page right does not wrap");
    pinyin_view(&state, &defaults, &view);
    state.selected = view.count - 1;
    selected = state.selected;
    step(&state, PINYIN_ACTION_DOWN, 0, &f);
    require(state.page == last && state.selected == selected, "last candidate down does not wrap");
    type_state(&state, "'", &f);
    pinyin_view(&state, &defaults, &view);
    require(!view.count && !view.total && !state.page && !state.selected,
        "trailing separator clears candidate page");
    require(step(&state, PINYIN_ACTION_COMMAND, 0, &f) == PINYIN_CONSUMED &&
        step(&state, PINYIN_ACTION_NEWLINE, 0, &f) == PINYIN_CONSUMED &&
        step(&state, PINYIN_ACTION_RIGHT, 0, &f) == PINYIN_CONSUMED &&
        step(&state, PINYIN_ACTION_DOWN, 0, &f) == PINYIN_CONSUMED &&
        !state.page && !state.selected && !f.commits, "empty candidates block commit and paging");
    step(&state, PINYIN_ACTION_BACKSPACE, 0, &f);
    pinyin_view(&state, &defaults, &view);
    require(!strcmp(state.preedit, "ni") && state.letters == 2 && view.count == 5,
        "separator backspace restores candidates");

    pinyin_reset(&state);
    require(pinyin_phrase_add(&pinyin_phrases, (PinyinPhrase){"aaaav", "你好你好你好"}),
        "last page alias");
    type_state(&state, "aaaav", &f);
    pinyin_view(&state, &defaults, &view);
    require(view.count > 0 && view.count < NEDIT_IME_CANDIDATES &&
        view.page == (view.total - 1) / NEDIT_IME_CANDIDATES, "partial last page available");
    require(pinyin_step(&state, &view,
        (PinyinEvent){PINYIN_ACTION_TEXT, '1' + view.count}, commit_text, &f) == PINYIN_CONSUMED &&
        !strcmp(state.preedit, "aaaav") && !f.commits,
        "missing last page number consumed without committing");
    require(step(&state, PINYIN_ACTION_TEXT, '1', &f) == PINYIN_CONSUMED &&
        !strcmp(f.text, "你好你好你好"), "valid last page number commits");
    pinyin_phrases.count = 0;
}

static void test_limits(void) {
    Fixture f = {0};
    PinyinState state;
    ImeView view;
    size_t i;
    pinyin_reset(&state);
    for (i = 0; i < PINYIN_MAX_LETTERS; ++i) type_state(&state, "a", &f);
    require(state.length == 31 && state.letters == 31, "31 letters accepted");
    type_state(&state, "B", &f);
    require(state.length == 31 && state.letters == 31 && state.preedit[30] == 'a' &&
        !state.preedit[31], "32nd letter consumed without appending");
    step(&state, PINYIN_ACTION_BACKSPACE, 0, &f);
    type_state(&state, "B", &f);
    require(state.length == 31 && state.letters == 31 && state.preedit[30] == 'b',
        "backspace frees letter capacity");

    pinyin_reset(&state);
    for (i = 0; i < PINYIN_MAX_LETTERS; ++i) type_state(&state, "a'", &f);
    require(state.length == PINYIN_PREEDIT_SIZE - 1 && state.letters == 31 &&
        !state.preedit[PINYIN_PREEDIT_SIZE - 1], "31 letters and separators fit");
    type_state(&state, "'B", &f);
    require(state.length == PINYIN_PREEDIT_SIZE - 1 && state.letters == 31 &&
        state.preedit[state.length - 1] == '\'', "full preedit rejects separator and letter");
    pinyin_view(&state, &defaults, &view);
    require(!view.count && !view.total, "full trailing separator has no candidates");
    require(step(&state, PINYIN_ACTION_TEXT, ' ', &f) == PINYIN_CONSUMED &&
        step(&state, PINYIN_ACTION_TEXT, '5', &f) == PINYIN_CONSUMED &&
        step(&state, PINYIN_ACTION_COMMAND, 0, &f) == PINYIN_CONSUMED &&
        !f.commits && !f.forwards, "full unmatched composition does not leak input");
    step(&state, PINYIN_ACTION_BACKSPACE, 0, &f);
    require(state.length == 61 && state.letters == 31 && state.preedit[60] == 'a',
        "separator deletion keeps letter limit");
    type_state(&state, "B", &f);
    require(state.length == 61 && state.letters == 31, "separator deletion does not free letter");
    step(&state, PINYIN_ACTION_BACKSPACE, 0, &f);
    type_state(&state, "B", &f);
    require(state.length == 61 && state.letters == 31 && state.preedit[60] == 'b',
        "full separated composition remains editable");
}

static void test_option_events(void) {
    Fixture f = {0};
    ImeView view;
    PinyinState state;
    const char *chosen;
    f.options = (PinyinOptions){.abbreviation = true, .fuzzy = PINYIN_FUZZY_N_L};
    pinyin_lookup("lh", 1, &f.options, &view);
    require(view.page == 1 && view.count > 1, "optional navigation fixture");
    chosen = view.candidates[1];
    type(&f, "lh");
    action(&f, INPUT_RIGHT);
    action(&f, INPUT_DOWN);
    type(&f, " ");
    action(&f, INPUT_IME_NEXT);
    require(run(&f) == 1 && !strcmp(f.text, chosen), "optional page and selection commit");
    memset(&f, 0, sizeof(f));
    f.options = (PinyinOptions){.abbreviation = true, .fuzzy = PINYIN_FUZZY_AN_ANG};
    type(&f, "j'suang'j ");
    action(&f, INPUT_IME_NEXT);
    require(run(&f) == 1 && !strcmp(f.text, "计算机"), "mixed fuzzy host commit");
    memset(&f, 0, sizeof(f));
    f.options.abbreviation = true;
    type(&f, "v'v");
    action(&f, INPUT_NEWLINE);
    action(&f, INPUT_SAVE);
    action(&f, INPUT_RIGHT);
    action(&f, INPUT_IME_NEXT);
    require(run(&f) == 1 && !f.commits && !f.forwards, "optional empty results block commit");
    pinyin_reset(&state);
    strcpy(state.preedit, "nh");
    state.length = state.letters = 2;
    state.page = (size_t)-1;
    state.selected = NEDIT_IME_CANDIDATES;
    pinyin_view(&state, &f.options, &view);
    require(state.page == (view.total - 1) / NEDIT_IME_CANDIDATES &&
        !state.selected, "optional state clamps page and selection");
    chosen = view.candidates[0];
    require(pinyin_step(&state, &view, (PinyinEvent){PINYIN_ACTION_TEXT, ' '},
        commit_text, &f) == PINYIN_CONSUMED && !strcmp(f.text, chosen) &&
        !strcmp(state.preedit, "h"), "abbreviated prefix on the last page leaves its suffix");
}

static void choose(PinyinState *state, Fixture *f, const char *text) {
    ImeView view;
    for (state->page = 0; ; ++state->page) {
        pinyin_view(state, &f->options, &view);
        for (unsigned i = 0; i < view.count; ++i) {
            if (strcmp(view.candidates[i], text)) continue;
            PinyinEvent event = {PINYIN_ACTION_TEXT, '1' + i};
            require(pinyin_step(state, &view, event, commit_text, f) == PINYIN_CONSUMED,
                "selection consumed");
            return;
        }
        require((view.page + 1) * NEDIT_IME_CANDIDATES < view.total, text);
    }
}

static void test_learning(void) {
    PinyinState state;
    ImeView view;
    Fixture f = {0};
    pinyin_learning_load(pinyin_learning, root, false);
    pinyin_reset(&state);
    type_state(&state, "nihaoshijie", &f);
    pinyin_view(&state, &defaults, &view);
    require(!strcmp(view.preedit, "ni'hao'shi'jie") && !strcmp(state.preedit, "nihaoshijie"),
        "continuous input shows syllables without changing the editable spelling");
    f.failures = 1;
    choose(&state, &f, "你好");
    require(!strcmp(state.preedit, "nihaoshijie") && !f.length &&
        access(pinyin_learning->path, F_OK) != 0, "rejected prefix neither learned nor removed");
    choose(&state, &f, "你好");
    require(!strcmp(f.text, "你好") && !strcmp(state.preedit, "shijie") &&
        !state.page && !state.selected && state.letters == 6, "commit a two-syllable prefix");
    pinyin_view(&state, &defaults, &view);
    require(!strcmp(view.preedit, "shi'jie"), "remaining syllables are segmented again");
    step(&state, PINYIN_ACTION_EXIT, 0, &f);
    require(!strcmp(f.text, "你好") && !state.length, "cancel leaves accepted prefix intact");

    type_state(&state, "ni'hao", &f);
    choose(&state, &f, "泥");
    require(!strcmp(state.preedit, "hao") && state.length == 3 && state.letters == 3,
        "prefix consumes an explicit separator");
    f.failures = 1;
    choose(&state, &f, "号");
    pinyin_lookup("nihao", 0, &defaults, &view);
    require(!strcmp(view.candidates[0], "你好") && !strcmp(state.preedit, "hao"),
        "failed suffix cannot publish a combination");
    choose(&state, &f, "号");
    require(!strcmp(f.text, "你好泥号") && !state.length, "suffix commits once on retry");
    pinyin_learning_load(pinyin_learning, root, true);
    pinyin_lookup("nihao", 0, &defaults, &view);
    require(!strcmp(view.candidates[0], "泥号") && !strcmp(view.candidates[1], "你好") &&
        !strcmp(view.preedit, "ni'hao"), "resident reload sees the editor's combined word");
    pinyin_lookup("ni", 0, &defaults, &view);
    require(!strcmp(view.candidates[0], "泥"), "prefix preference learned separately");
    require(pinyin_phrase_add(&pinyin_phrases, (PinyinPhrase){"nihao", "手动"}), "manual phrase");
    type_state(&state, "nihao", &f);
    pinyin_view(&state, &defaults, &view);
    require(!strcmp(view.candidates[0], "手动") && !strcmp(view.candidates[1], "泥号"),
        "manual phrases stay above learned combinations");
    choose(&state, &f, "手动");
    pinyin_phrases.count = 0;
    require(!candidate("nihao", "手动", &defaults), "deleted manual phrase stays deleted");

    type_state(&state, "xian", &f);
    choose(&state, &f, "先");
    require(native_writes > 1 && !candidate("xi'an", "先", &defaults),
        "learned single syllable cannot cross a separator");
    f.options.abbreviation = true;
    type_state(&state, "nh", &f);
    choose(&state, &f, "你好");
    pinyin_learning_load(pinyin_learning, root, false);
    pinyin_lookup("nh", 0, &f.options, &view);
    require(!strcmp(view.candidates[0], "你好") && !strcmp(view.preedit, "n'h") &&
        !candidate("nh", "你好", &defaults), "abbreviation preference respects current settings");

    FILE *file = fopen(pinyin_learning->path, "ab");
    require(file && fputs("short", file) >= 0 && !fclose(file), "interrupted log append");
    pinyin_learning_load(pinyin_learning, root, false);
    type_state(&state, "ni", &f);
    choose(&state, &f, "你");
    pinyin_learning_load(pinyin_learning, root, false);
    pinyin_lookup("ni", 0, &defaults, &view);
    require(!strcmp(view.candidates[0], "你") && !strcmp(view.candidates[1], "泥") &&
        candidate("nihao", "泥号", &defaults), "short tail repaired without losing older entries");

    char key[PINYIN_MAX_LETTERS + 1];
    memset(key, 'a', PINYIN_MAX_LETTERS);
    key[PINYIN_MAX_LETTERS] = 0;
    f = (Fixture){0};
    type_state(&state, key, &f);
    for (unsigned i = 0; i < PINYIN_MAX_LETTERS; ++i) choose(&state, &f, "啊");
    pinyin_learning_load(pinyin_learning, root, false);
    pinyin_lookup(key, 0, &defaults, &view);
    require(!state.length && f.length == PINYIN_PHRASE_BYTES &&
        !strcmp(view.candidates[0], f.text) && strlen(view.preedit) == 2 * PINYIN_MAX_LETTERS - 1,
        "maximum length combination round trips without losing any syllable");

    f = (Fixture){0};
    for (unsigned i = 0; i < 2 * PINYIN_PHRASE_LIMIT; ++i) {
        type_state(&state, "ni", &f);
        choose(&state, &f, i % 2 ? "你" : "泥");
    }
    struct stat status;
    require(!stat(pinyin_learning->path, &status) &&
        (size_t)status.st_size <= 2 * PINYIN_PHRASE_LIMIT * sizeof(PinyinLearned),
        "preference changes compact the append log");
    pinyin_learning_load(pinyin_learning, root, false);
    pinyin_lookup("ni", 0, &defaults, &view);
    require(!strcmp(view.candidates[0], "你") && !strcmp(view.candidates[1], "泥") &&
        candidate("nihao", "泥号", &defaults), "compaction preserves rankings and other keys");
}

static void test_compaction(void) {
    PinyinLearning *local = pinyin_learning, shared;
    const PinyinLearned old = {.phrase = {"bing", "冰"}}, added = {.phrase = {"dong", "冬"}};
    char path[FILENAME_MAX], temporary[FILENAME_MAX + 4], backup[FILENAME_MAX + 4];
    strcpy(path, local->path);
    snprintf(temporary, sizeof(temporary), "%s.tmp", path);
    snprintf(backup, sizeof(backup), "%s.bak", path);
    FILE *file = fopen(path, "wb");
    require(file != NULL, "create full learning log");
    for (unsigned i = 0; i < 2 * PINYIN_PHRASE_LIMIT; ++i)
        require(fwrite(&old, sizeof(old), 1, file) == 1, "fill learning log");
    require(!fclose(file), "close full learning log");

    for (int failure = FAIL_OPEN; failure <= FAIL_ROLLBACK; ++failure) {
        pinyin_learning_load(local, root, true);
        native_writes = 0;
        fault = failure;
        pinyin_learn(&added);
        fault = NO_FAULT;
        require(local->count == 2 && local->records == 2 * PINYIN_PHRASE_LIMIT,
            "failed compaction retains choice and pending compaction");
        struct stat status;
        require(!stat(failure == FAIL_ROLLBACK ? backup : path, &status) &&
            (size_t)status.st_size == 2 * PINYIN_PHRASE_LIMIT * sizeof(old) &&
            access(temporary, F_OK), "failed compaction keeps complete old log");
        pinyin_learning_load(&shared, root, true);
        require(shared.path[0] && shared.count == 1 && !strcmp(shared.items[0].phrase.text, "冰") &&
            !access(path, F_OK) && access(backup, F_OK), "reload recovers previous selection");
    }

    const char *sidecars[] = {temporary, backup};
    for (unsigned i = 0; i < 2; ++i) {
        file = fopen(sidecars[i], "wb");
        require(file && fputs("keep", file) >= 0 && !fclose(file), "existing learning sidecar");
        pinyin_learning_load(local, root, true);
        pinyin_learn(&added);
        pinyin_learning = &shared;
        native_writes = 0;
        pinyin_learn(&added);
        pinyin_learning = local;
        require(!native_writes, "borrowing the resident cache uses foreground I/O");
        char data[5];
        file = fopen(sidecars[i], "rb");
        require(file && fread(data, 1, sizeof(data), file) == 4 && !memcmp(data, "keep", 4) &&
            !fclose(file) && !unlink(sidecars[i]), "existing sidecar left untouched");
        pinyin_learning_load(&shared, root, true);
        require(shared.count == 1 && !strcmp(shared.items[0].phrase.text, "冰"),
            "sidecar conflict does not replace the log");
    }

    pinyin_learn(&added);
    pinyin_learning_load(local, root, false);
    require(local->records == 2 && local->count == 2 && !strcmp(local->items[0].phrase.text, "冰") &&
        !strcmp(local->items[1].phrase.text, "冬"), "retry persists both choices after short writes");
}

static void test_prediction(void) {
    PinyinLearning local = {0}, *saved = pinyin_learning;
    pinyin_learning = &local;
    PinyinState state;
    ImeView view;
    Fixture f = {.options = {.prediction = true}};
    pinyin_reset(&state);
    type_state(&state, "nihao", &f);
    f.failures = 1;
    choose(&state, &f, "你好");
    require(!state.suggestions && !strcmp(state.preedit, "nihao"), "no suggestions after failed commit");
    choose(&state, &f, "你好");
    pinyin_view(&state, &f.options, &view);
    require(pinyin_active(&state) && !state.length && view.preedit[0] && view.count >= 2,
        "suggestions display without occupying editable letters");
    unsigned learned = local.count;
    f.failures = 1;
    choose(&state, &f, "世界");
    require(state.suggestions && !strcmp(f.text, "你好"), "failed suggestion can be retried");
    choose(&state, &f, "世界");
    require(!strcmp(f.text, "你好世界") && local.count == learned,
        "suggestion inserts only its tail without fabricating a Pinyin spelling");
    type_state(&state, "nihao ", &f);
    require(state.suggestions && step(&state, PINYIN_ACTION_EXIT, 0, &f) == PINYIN_CONSUMED &&
            !pinyin_active(&state), "Esc dismisses predictions");
    type_state(&state, "nihao ", &f);
    type_state(&state, "zhongguo", &f);
    require(!state.suggestions && !strcmp(state.preedit, "zhongguo"),
        "typing replaces the prediction panel");
    choose(&state, &f, "中国");
    require(state.suggestions && step(&state, PINYIN_ACTION_COMMAND, 0, &f) == PINYIN_FORWARD &&
        !pinyin_active(&state) && !strcmp(f.text, "你好世界你好你好中国"),
        "commands do not accept an unrequested prediction");
    type_state(&state, "jisuan", &f);
    choose(&state, &f, "计算");
    choose(&state, &f, "机");
    require(strstr(f.text, "计算机") != NULL, "dictionary completions match both spelling and Chinese");
    require(pinyin_phrase_add(&pinyin_phrases, (PinyinPhrase){"hello", "你好同学"}), "custom continuation");
    type_state(&state, "nihao ", &f);
    pinyin_view(&state, &f.options, &view);
    require(!strcmp(view.candidates[0], "同学"), "personal continuation ranked first");
    step(&state, PINYIN_ACTION_DOWN, 0, &f);
    step(&state, PINYIN_ACTION_NEWLINE, 0, &f);
    require(strstr(f.text, "你好吗") != NULL, "Enter accepts the selected suggestion");
    pinyin_phrases.count = 0;
    pinyin_learning = saved;
}

static uint32_t previous_letter(void *context) {
    (void)context;
    return 'B';
}

static void test_typography(void) {
    PinyinLearning local = {0}, *saved = pinyin_learning;
    pinyin_learning = &local;
    PinyinState state;
    Fixture f = {.options = {.typography = true}};
    pinyin_reset(&state);
    require(pinyin_phrase_add(&pinyin_phrases, (PinyinPhrase){"mix", "中文API接口,版本3.14!"}) &&
        pinyin_phrase_add(&pinyin_phrases, (PinyinPhrase){"code", "f(中文API,3.14);"}) &&
        pinyin_phrase_add(&pinyin_phrases, (PinyinPhrase){"url", "https://例子.cn/x?z=3.14"}),
        "mixed personal phrases");
    type_state(&state, "mix code url ", &f);
    require(!strcmp(f.text, "中文 API 接口，版本3.14!f(中文API,3.14);https://例子.cn/x?z=3.14"),
        "only prose receives spaces and punctuation");
    require(pinyin_phrase_add(&pinyin_phrases, (PinyinPhrase){"pi", "3.14"}), "numeric phrase");
    type_state(&state, "pi.", &f);
    require(!strcmp(f.text + f.length - 5, "3.14."), "punctuation after a numeric alias stays ASCII");
    type_state(&state, "nihao,nihao ", &f);
    pinyin_language(&state);
    require(pinyin_english(&state, 'A', commit_text, &f) &&
        !pinyin_english(&state, 'B', commit_text, &f), "first English letter is spaced only once");
    pinyin_language(&state);
    type_state(&state, "nihao .", &f);
    require(strstr(f.text, "你好，你好 A 你好。") != NULL, "language switches keep boundaries");
    require(step(&state, PINYIN_ACTION_TEXT, '3', &f) == PINYIN_FORWARD &&
        step(&state, PINYIN_ACTION_TEXT, '.', &f) == PINYIN_FORWARD, "decimal point stays ASCII");
    type_state(&state, "nihao ", &f);
    pinyin_reset(&state);
    require(step(&state, PINYIN_ACTION_TEXT, ',', &f) == PINYIN_FORWARD, "no stale punctuation after reset");

    f = (Fixture){.options = {.typography = true}};
    type(&f, "nihao ");
    action(&f, INPUT_IME_NEXT);
    PinyinEditor editor = {.host = host(&f), .previous = previous_letter};
    editor.host.size = sizeof(editor);
    require(pinyin_run(&editor.host, &f.options) == 1 && editor.typography && !strcmp(f.text, " 你好"),
        "editor cursor context contributes a single space");
    f = (Fixture){0};
    type(&f, "mix ,");
    action(&f, INPUT_IME_NEXT);
    require(run(&f) == 1 && !strcmp(f.text, "中文API接口,版本3.14!") &&
        f.forwards == 1 && f.forwarded_characters[0] == ',', "typography off preserves original input");
    pinyin_phrases.count = 0;
    pinyin_learning = saved;
}

static void test_host(void) {
    Fixture f = {0};
    ImeHost h = host(&f);
    require(pinyin_run(NULL, &defaults) == -1, "null host");
    h.abi ^= 1;
    require(pinyin_run(&h, &defaults) == -1 && f.draws == 0, "ABI rejected before callbacks");
    h = host(&f);
    h.size = sizeof(h) - 1;
    require(pinyin_run(&h, &defaults) == -1 && f.draws == 0, "short host");
    h = host(&f);
    h.commit = NULL;
    require(pinyin_run(&h, &defaults) == -1, "missing callback");
}

static void test_argument(void) {
    char good[80];
    char *args[] = {"nedit-pinyin.tns", good, NULL};
    Fixture f = {0};
    ImeHost h = host(&f);
    static const char *const invalid[] = {"", "1234", "--other=1234", "--nedit-ime=",
        "--nedit-ime=0", "--nedit-ime=1", "--nedit-ime=0x10000000",
        "--nedit-ime= 10000000", "--nedit-ime=-10000000", "--nedit-ime=10000000junk",
        "--nedit-ime=10000000 ", "--nedit-ime=ffffffffffffffffffff"};
    size_t i;
    snprintf(good, sizeof(good), "--nedit-ime=%llx", (unsigned long long)(uintptr_t)&h);
    require(pinyin_argument(2, args) == (uintptr_t)&h, "pointer round trip");
    action(&f, INPUT_IME_NEXT);
    require(pinyin_module_main(2, args) == 1, "module accepts borrowed caller stack");
    require(!pinyin_argument(1, args) && !pinyin_argument(3, args), "exact argument count");
    require(!pinyin_argument(2, NULL), "null argv");
    require(config_opens == 1 && !config_open, "module closes shared configuration");
    memset(&f, 0, sizeof(f));
    configured = (PinyinOptions){.abbreviation = true, .fuzzy = PINYIN_FUZZY_AN_ANG};
    type(&f, "j'suang'j ");
    action(&f, INPUT_IME_NEXT);
    require(pinyin_module_main(2, args) == 1 && !strcmp(f.text, "计算机"),
        "module loads shared abbreviation and fuzzy options");
    memset(&f, 0, sizeof(f));
    configured = (PinyinOptions){.prediction = true, .typography = true};
    type(&f, "zhongguo 1!");
    action(&f, INPUT_IME_NEXT);
    require(pinyin_module_main(2, args) == 1 && !strcmp(f.text, "中国人民！"),
        "module loads shared prediction and Chinese punctuation settings");
    configured = defaults;
    args[1] = "--nedit-ime=1800d40c";
    require(pinyin_argument(2, args) == 0x1800d40cu, "native OS task stack pointer");
    for (i = 0; i < sizeof(invalid) / sizeof(*invalid); ++i) {
        args[1] = (char *)invalid[i];
        require(!pinyin_argument(2, args), invalid[i]);
    }
    snprintf(good, sizeof(good), "--nkits-system-ime=%llx", (unsigned long long)(uintptr_t)&h);
    args[1] = good;
    require(pinyin_system_argument(2, args) == (uintptr_t)&h, "system pointer round trip");
    require(!pinyin_argument(2, args), "system argument is not a legacy call");
    require(!pinyin_system_argument(1, args) && !pinyin_system_argument(3, args),
            "system exact argument count");
    require(!pinyin_system_argument(2, NULL), "system null argv");
    for (i = 0; i < sizeof(invalid) / sizeof(*invalid); ++i) {
        const char *value = invalid[i];
        if (!strncmp(value, "--nedit-ime=", 12)) {
            snprintf(good, sizeof(good), "--nkits-system-ime=%s", value + 12);
            args[1] = good;
        } else {
            args[1] = (char *)value;
        }
        require(!pinyin_system_argument(2, args), value);
    }
    startup = true;
    require(pinyin_module_main(1, args) == 0 && !help_count, "startup returns silently");
    startup = false;
    allow_help = true;
    require(pinyin_module_main(1, args) == -1 && help_count == 1, "standalone help");
}


int main(void) {
    require(mkdtemp(root) != NULL, "temporary documents");
    test_dictionary();
    test_personal();
    test_matching();
    test_option_events();
    test_composition();
    test_forwarding();
    test_state();
    test_navigation();
    test_limits();
    test_host();
    test_learning();
    test_compaction();
    test_prediction();
    test_typography();
    test_argument();
    char directory[128];
    snprintf(directory, sizeof(directory), "%s/ndless/nkits", root);
    require(!unlink(pinyin_learning->path) && !rmdir(directory), "remove learning log");
    snprintf(directory, sizeof(directory), "%s/ndless", root);
    require(!rmdir(directory) && !rmdir(root), "remove temporary documents");
    puts("pinyin tests passed");
    return 0;
}
