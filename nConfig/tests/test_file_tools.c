#include "../src/file_tools.c"

#include <assert.h>
#include <unistd.h>

static char root[] = "/tmp/nconfig-tools-XXXXXX";
static char message[FILENAME_MAX + 128];
static const char *input, *extension;
static int initial_size, all_documents = 1;
static bool short_write;
static const struct Step {
    int choice;
    unsigned selected;
    const char *item;
} *steps;

const char *get_documents_dir(void) { return root; }
const char *ui_text(const char *en, const char *zh, const char *fr) {
    (void)zh; (void)fr;
    return en;
}
void nconfig_error(const char *error) { strcpy(message, error); }
void ui_message(const char *title, const char *body) {
    (void)title;
    strcpy(message, body);
}
bool ui_canvas_open(UiCanvas *canvas) { (void)canvas; return true; }
void ui_canvas_close(UiCanvas *canvas) { (void)canvas; }
int ui_menu(UiCanvas *canvas, const char *title, const char *const *items, unsigned count, unsigned selected) {
    (void)canvas; (void)title;
    const struct Step *step = steps++;
    assert(selected == step->selected);
    if (step->choice >= 0) {
        assert((unsigned)step->choice < count);
        assert(!strcmp(step->item, items[step->choice]));
    }
    return step->choice;
}
bool ui_form(const char *title, UiField *fields, unsigned count) {
    (void)title;
    if (!input) return false;
    strcpy(fields[0].text, input);
    input = NULL;
    if (extension) {
        strcpy(fields[1].text, extension);
        if (count == 4) *fields[3].value = all_documents;
    } else if (count == 3) *fields[2].value = initial_size;
    return true;
}
void quick_menu(bool apps, QuickLaunch *launch) { (void)apps; (void)launch; abort(); }
void quick_folders(const char *path, QuickLaunch *launch) { (void)path; (void)launch; abort(); }
void listing_page(UiCanvas *canvas) { (void)canvas; abort(); }
void listing_toggle(const char *path) { (void)path; abort(); }
bool listing_hidden(const char *path) { return strstr(path, "/Hidden") != NULL; }
static const char *program;
bool nconfig_pick_file(char *path) {
    if (!program) return false;
    strcpy(path, program);
    return true;
}
bool quick_pin(const char *path, bool app, const char **error) {
    (void)path; (void)app; (void)error;
    abort();
}
int resident_open(const char *path, int flags, int mode) { return open(path, flags, mode); }
int resident_errno(void) { return errno; }
int resident_write(int fd, const void *data, unsigned size) {
    return write(fd, data, short_write ? size - 1 : size);
}
int resident_close(int fd) { return close(fd); }
int resident_remove(const char *path) { return unlink(path); }

static void put(const char *path, const char *data) {
    FILE *file = fopen(path, "wb");
    assert(file && fputs(data, file) >= 0 && !fclose(file));
}

static void test_search(void) {
    QuickLaunch launch;
    char current[FILENAME_MAX], expected[FILENAME_MAX];
    snprintf(current, sizeof(current), "%s/Notes/local.txt", root);
    snprintf(expected, sizeof(expected), "%s/资料/数学.TXT.tns", root);
    assert(!mkdir("Notes", 0700) && !mkdir("资料", 0700));
    put("Notes/local.txt", "local");
    for (int i = 0; i < 131; ++i) {
        char name[48];
        snprintf(name, sizeof(name), "资料/%03d.txt", i);
        put(name, "");
    }
    put("资料/数学.TXT.tns", "*TIMLP0700");
    put("资料/数学.txtz", "wrong extension");
    put("资料/数学.bin", "wrong extension");
    put("资料/物理.txt", "other");
    assert(!mkdir("Hidden", 0700));
    put("Hidden/数学.txt", "hidden");

    extension = ".txt";
    input = "";
    steps = (const struct Step[]){{132, 0, "资料/数学.TXT.tns"}, {2, 0, "Properties"},
        {-1, 2, NULL}, {132, 132, "资料/数学.TXT.tns"}, {1, 0, "Open with"},
        {-1, 0, NULL}, {1, 1, "Open with"}, {3, 0, "nTexts"}};
    file_tools(FILE_SEARCH, current, &launch);
    assert(strstr(message, "TI-Nspire document") && strstr(message, "10 bytes") && strstr(message, expected));
    assert(!strcmp(launch.program, "nTexts.tns") && !strcmp(launch.path, expected));

    input = "数学";
    steps = (const struct Step[]){{0, 0, "资料/数学.TXT.tns"}, {0, 0, "Open"}};
    file_tools(FILE_SEARCH, current, &launch);
    assert(!launch.program[0] && !strcmp(launch.path, expected));
    input = "数学";
    all_documents = 0;
    file_tools(FILE_SEARCH, current, &launch);
    assert(!launch.program[0] && !launch.path[0] && !strcmp(message, "No matches"));
    input = "LOCAL";
    steps = (const struct Step[]){{0, 0, "local.txt"}, {0, 0, "Open"}};
    file_tools(FILE_SEARCH, current, &launch);
    assert(!launch.program[0] && !strcmp(launch.path, current));
    extension = NULL;

    steps = (const struct Step[]){{4, 0, "nSee"}};
    file_tools(FILE_OPEN_WITH, expected, &launch);
    assert(!strcmp(launch.program, "nsee.tns") && !strcmp(launch.path, expected));
    steps = (const struct Step[]){{-1, 0, NULL}};
    file_tools(FILE_OPEN_WITH, current, &launch);
    assert(!launch.program[0] && !launch.path[0]);
    file_tools(FILE_OPEN_WITH, root, &launch);
    assert(!launch.path[0] && !strcmp(message, "Not a file"));
    const struct Step custom[] = {{5, 0, "Choose another program..."}};
    steps = custom;
    program = expected;
    file_tools(FILE_OPEN_WITH, current, &launch);
    assert(!*launch.path && !*launch.program && strstr(message, "Ndless"));
    char viewer[FILENAME_MAX];
    snprintf(viewer, sizeof(viewer), "%s/viewer.tns", root);
    put(viewer, "Zehn");
    steps = custom;
    program = viewer;
    file_tools(FILE_OPEN_WITH, current, &launch);
    assert(!strcmp(launch.path, current) && !strcmp(launch.program, viewer));
    program = NULL;
}

static void test_create(void) {
    char current[FILENAME_MAX], folder[FILENAME_MAX], expected[FILENAME_MAX];
    QuickLaunch launch;
    snprintf(current, sizeof(current), "%s/Notes/local.txt", root);
    snprintf(folder, sizeof(folder), "%s/Notes/", root);
    snprintf(expected, sizeof(expected), "%s/Notes/数据.bin", root);
    input = "数据.bin";
    initial_size = 2049;
    steps = (const struct Step[]){{1, 0, "Binary file"}};
    file_tools(FILE_CREATE, current, &launch);
    assert(!strcmp(launch.program, "nhex.tns") && !strcmp(launch.path, expected));
    FILE *file = fopen(expected, "rb");
    assert(file);
    for (int i = 0; i < initial_size; ++i) assert(fgetc(file) == 0);
    assert(fgetc(file) == EOF && !ferror(file) && !fclose(file));
    file_tools(FILE_PROPERTIES, expected, &launch);
    assert(strstr(message, "Binary file") && strstr(message, "2049 bytes") && strstr(message, expected));
    file_tools(FILE_PROPERTIES, folder, &launch);
    assert(strstr(message, "Folder") && strstr(message, "2054 bytes"));

    input = "测试.txt";
    steps = (const struct Step[]){{0, 0, "Text file"}};
    file_tools(FILE_CREATE, folder, &launch);
    snprintf(expected, sizeof(expected), "%s/Notes/测试.txt", root);
    assert(!strcmp(launch.program, "nedit.tns") && !strcmp(launch.path, expected));
    struct stat st;
    assert(!stat(expected, &st) && !st.st_size);

    input = "local.txt";
    steps = (const struct Step[]){{1, 0, "Binary file"}, {-1, 1, NULL}};
    file_tools(FILE_CREATE, folder, &launch);
    assert(!launch.program[0] && !launch.path[0] && !strcmp(message, "Destination exists"));
    char text[6];
    file = fopen(current, "rb");
    assert(file && fread(text, 1, sizeof(text), file) == 5 && !memcmp(text, "local", 5) && !fclose(file));
    input = "../escape.bin";
    steps = (const struct Step[]){{1, 0, "Binary file"}, {-1, 1, NULL}};
    file_tools(FILE_CREATE, folder, &launch);
    assert(!launch.path[0] && stat("escape.bin", &st) && errno == ENOENT);
    input = "partial.bin";
    short_write = true;
    steps = (const struct Step[]){{1, 0, "Binary file"}, {-1, 1, NULL}};
    file_tools(FILE_CREATE, current, &launch);
    assert(!launch.path[0] && stat("Notes/partial.bin", &st) && errno == ENOENT);
    assert(!stat(current, &st) && st.st_size == 5);
}

int main(void) {
    char cwd[FILENAME_MAX], error[FILENAME_MAX + 160];
    assert(getcwd(cwd, sizeof(cwd)) && mkdtemp(root) && !chdir(root));
    test_search();
    test_create();
    assert(!chdir(cwd) && files_delete(root, error, sizeof(error)));
    puts("nConfig file tools tests passed");
    return 0;
}
