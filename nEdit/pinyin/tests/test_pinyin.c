#include "engine.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int pinyin_module_main(int argc, char **argv);

static void require(bool ok, const char *name) {
    if (!ok) {
        fprintf(stderr, "FAIL %s\n", name);
        exit(1);
    }
}

int show_msgbox(const char *title, const char *message) {
    (void)title; (void)message;
    require(false, "valid module call reached standalone help");
    return 0;
}

static bool candidate(const char *key, const char *text) {
    ImeView view;
    size_t page = 0;
    do {
        unsigned i;
        pinyin_lookup(key, page, &view);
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
        require(candidate(words[i][0], words[i][1]), words[i][0]);
    require(candidate("xian", "先"), "joined single syllable");
    require(!candidate("xi'an", "先"), "apostrophe requires syllable boundary");
    require(!candidate("x'ian", "西安"), "apostrophe not discarded");
    require(!candidate("'ni", "你"), "leading apostrophe");
    require(!candidate("ni'", "你"), "trailing apostrophe");
    require(!candidate("ni''hao", "你好"), "double apostrophe");
    pinyin_lookup("ni", 0, &first);
    pinyin_lookup("ni", 1, &second);
    require(first.total > 5 && first.count == 5 && second.count >= 2, "candidate pages");
    require(second.page == 1 && second.total == first.total, "page metadata");
    require(strcmp(first.candidates[0], second.candidates[0]) != 0, "page content");
    pinyin_lookup("ni", (size_t)-1, &last);
    require(last.page == (first.total - 1) / 5 && last.count > 0, "last page clamp");
    require(!strcmp(first.candidates[0], "你"), "source frequency ranking");
    pinyin_lookup("zzzzzz", 0, &last);
    require(last.count == 0 && last.total == 0, "unknown syllables");
    pinyin_lookup("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", 0, &last);
    require(last.count == 0, "lookup length limit");
}

typedef struct {
    InputEvent events[256];
    size_t count, next;
    char text[1024], preedit[PINYIN_PREEDIT_SIZE], order[1024];
    size_t length, order_length;
    unsigned commits, failures, forwards, draws;
    InputAction forwarded[32];
    bool close;
    size_t page;
    unsigned selected;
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
    return pinyin_run(&h);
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
        pinyin_lookup("hao", 0, &view);
        require(view.count >= 5, "numeric candidates available");
        for (i = 0; i < 5; ++i) {
            memset(&f, 0, sizeof(f));
            type(&f, "hao");
            action(&f, INPUT_CHARACTER);
            f.events[f.count - 1].character = '1' + i;
            action(&f, INPUT_IME_NEXT);
            require(run(&f) == 1 && !strcmp(f.text, view.candidates[i]), "number chooses");
        }
    }

    memset(&f, 0, sizeof(f));
    pinyin_lookup("ni", 1, &view);
    type(&f, "ni");
    action(&f, INPUT_RIGHT);
    action(&f, INPUT_DOWN);
    type(&f, " ");
    action(&f, INPUT_IME_NEXT);
    require(run(&f) == 1 && !strcmp(f.text, view.candidates[1]), "page and selection arrows");

    memset(&f, 0, sizeof(f));
    pinyin_lookup("ni", 0, &view);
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
    require(run(&f) == 1 && !strcmp(f.text, "你"), "backspace separator");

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

static void test_host(void) {
    Fixture f = {0};
    ImeHost h = host(&f);
    require(pinyin_run(NULL) == -1, "null host");
    h.abi ^= 1;
    require(pinyin_run(&h) == -1 && f.draws == 0, "ABI rejected before callbacks");
    h = host(&f);
    h.size = sizeof(h) - 1;
    require(pinyin_run(&h) == -1 && f.draws == 0, "short host");
    h = host(&f);
    h.commit = NULL;
    require(pinyin_run(&h) == -1, "missing callback");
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
    args[1] = "--nedit-ime=1800d40c";
    require(pinyin_argument(2, args) == 0x1800d40cu, "native OS task stack pointer");
    for (i = 0; i < sizeof(invalid) / sizeof(*invalid); ++i) {
        args[1] = (char *)invalid[i];
        require(!pinyin_argument(2, args), invalid[i]);
    }
}


int main(void) {
    test_dictionary();
    test_composition();
    test_host();
    test_argument();
    puts("pinyin tests passed");
    return 0;
}
