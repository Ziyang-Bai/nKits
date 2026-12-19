#include "recycle.h"
#include "documents.h"
#include "files.h"
#include "ui.h"
#include "common/resident.h"

#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char root[] = "/tmp/nconfig-bin-XXXXXX";
static char message[FILENAME_MAX + 160];
static int answer;
static bool short_write, enabled;
static unsigned confirmations, refreshes;
static const struct Step {
    int choice;
    const char *item;
} *steps;

const char *get_documents_dir(void) { return root; }
bool documents_recycle_enabled(void) { return enabled; }
bool documents_set_recycle(bool on, const char **error) { (void)error; enabled = on; return true; }
void refresh_docbrowser(int event) { (void)event; ++refreshes; }
void wait_no_key_pressed(void) {}
const char *ui_text(const char *en, const char *zh, const char *fr) {
    (void)zh; (void)fr;
    return en;
}
void nconfig_error(const char *error) { strcpy(message, error); }
void ui_message(const char *title, const char *body) { (void)title; strcpy(message, body); }
bool ui_canvas_open(UiCanvas *canvas) { (void)canvas; return true; }
void ui_canvas_close(UiCanvas *canvas) { (void)canvas; }
int ui_confirm(const char *title, const char *body, const char *first, const char *second) {
    (void)title; (void)first; (void)second;
    strcpy(message, body);
    ++confirmations;
    return answer;
}
int ui_menu(UiCanvas *canvas, const char *title, const char *const *items,
            unsigned count, unsigned selected) {
    (void)canvas; (void)title; (void)selected;
    const struct Step *step = steps++;
    if (step->choice >= 0) {
        assert((unsigned)step->choice < count);
        assert(!strcmp(items[step->choice], step->item));
    }
    return step->choice;
}
int resident_open(const char *path, int flags, int mode) { return open(path, flags, mode); }
int resident_write(int fd, const void *data, unsigned size) {
    return write(fd, data, short_write ? size - 1 : size);
}
int resident_close(int fd) { return close(fd); }
int resident_remove(const char *path) { return unlink(path); }
int resident_rename(const char *from, const char *to) {
    if (!access(to, F_OK)) { errno = EEXIST; return -1; }
    return rename(from, to);
}

static void put(const char *path, const char *text) {
    FILE *file = fopen(path, "wb");
    assert(file && fputs(text, file) >= 0 && !fclose(file));
}

static void expect(const char *path, const char *text) {
    char buffer[64];
    FILE *file = fopen(path, "rb");
    assert(file && fread(buffer, 1, sizeof(buffer), file) == strlen(text));
    assert(!memcmp(buffer, text, strlen(text)) && !fclose(file));
}

static void test_versions(void) {
    char path[FILENAME_MAX];
    snprintf(path, sizeof(path), "%s/笔记.tns", root);
    assert(!recycle_tools(NULL) && !strcmp(message, "The bin is empty."));
    put(path, "old");
    answer = 2;
    assert(!recycle_tools(path));
    expect(path, "old");
    assert(access(NCONFIG_TRASH_DIR, F_OK) && errno == ENOENT);
    answer = 1;
    short_write = true;
    assert(!recycle_tools(path));
    expect(path, "old");
    short_write = false;
    assert(recycle_tools(path) && access(path, F_OK) && errno == ENOENT);
    put(path, "new");
    assert(recycle_tools(path));
    put(path, "current");
    steps = (const struct Step[]){{0, "[2] 笔记.tns"}, {0, "Restore"}, {-1, NULL}};
    assert(!recycle_tools(NULL) && !strcmp(message, "Destination exists"));
    expect(path, "current");
    assert(!unlink(path));
    steps = (const struct Step[]){{1, "[1] 笔记.tns"}, {0, "Restore"}, {-1, NULL}};
    assert(recycle_tools(NULL));
    expect(path, "old");
    assert(!unlink(path));
    steps = (const struct Step[]){{0, "[2] 笔记.tns"}, {0, "Restore"}};
    assert(recycle_tools(NULL));
    expect(path, "new");
}

static void test_folder(void) {
    char path[FILENAME_MAX];
    snprintf(path, sizeof(path), "%s/Notes/Work/", root);
    assert(!mkdir("Notes", 0700) && !mkdir(path, 0700));
    put("Notes/Work/data", "safe");
    assert(recycle_tools(path) && !rmdir("Notes"));
    UiCanvas canvas;
    steps = (const struct Step[]){{1, "Turn on"}, {1, "Turn off"}, {2, "Open recycle bin"},
        {0, "[1] Notes/Work/"}, {0, "Restore"}, {-1, NULL}};
    recycle_page(&canvas);
    assert(!enabled && refreshes == 1);
    expect("Notes/Work/data", "safe");
    assert(recycle_tools(path));
    answer = 2;
    steps = (const struct Step[]){{0, "[1] Notes/Work/"}, {1, "Permanently delete"}, {-1, NULL}};
    assert(!recycle_tools(NULL));
    assert(strstr(message, "Notes/Work/") && strstr(message, "all its contents"));
    expect(NCONFIG_TRASH_DIR "/00000001.DEL/data", "safe");
    answer = 1;
    steps = (const struct Step[]){{0, "[1] Notes/Work/"}, {1, "Permanently delete"}};
    assert(recycle_tools(NULL));
    assert(access(NCONFIG_TRASH_DIR "/00000001.DEL", F_OK) && errno == ENOENT);
    assert(access(NCONFIG_TRASH_DIR "/00000001.INF", F_OK) && errno == ENOENT);
    expect("笔记.tns", "new");
}

static void test_protected(void) {
    const char *forbidden[] = {"", "/", "/ndless", "/ndless/nkits/", "/NDLESS/nkits/Trash",
        "/ndless/nkits/trash/user", "/../outside", "/USB", "/usb/other", "/Notes\\..\\outside",
        "/Notes/.. /outside", "/ndless/nkits/trash./user"};
    put(NCONFIG_TRASH_DIR "/user", "foreign");
    unsigned before = confirmations;
    char path[FILENAME_MAX];
    for (size_t i = 0; i < sizeof(forbidden) / sizeof(*forbidden); ++i) {
        snprintf(path, sizeof(path), "%s%s", root, forbidden[i]);
        assert(!recycle_tools(path));
    }
    assert(confirmations == before);
    expect(NCONFIG_TRASH_DIR "/user", "foreign");
    snprintf(path, sizeof(path), "%s/Notes/data", root);
    put(path, "keep");
    put(NCONFIG_TRASH_DIR "/00000001.DEL", "foreign");
    assert(recycle_tools(path));
    FILE *info = fopen(NCONFIG_TRASH_DIR "/00000002.INF", "r+b");
    assert(info && !fseek(info, -(long)sizeof("Notes/data"), SEEK_END));
    assert(fputs("../escape!", info) >= 0 && !fclose(info));
    steps = NULL;
    assert(!recycle_tools(NULL) && !strcmp(message, "The bin is empty."));
    expect(NCONFIG_TRASH_DIR "/00000001.DEL", "foreign");
    expect(NCONFIG_TRASH_DIR "/00000002.DEL", "keep");
}

int main(void) {
    char cwd[FILENAME_MAX], error[FILENAME_MAX + 160];
    assert(getcwd(cwd, sizeof(cwd)) && mkdtemp(root) && !chdir(root));
    test_versions();
    test_folder();
    test_protected();
    assert(!chdir(cwd) && files_delete(root, error, sizeof(error)));
    puts("nConfig recycle tests passed");
    return 0;
}
