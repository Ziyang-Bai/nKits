void refresh_osscr(void);
#include "../src/listing.c"

#include <assert.h>
#include <limits.h>
#include <sys/stat.h>
#include <unistd.h>

static char root[] = "/tmp/nconfig-listing-XXXXXX";
static Listing active;
static int confirm = 1;
static bool edit;
static const int *choices;

const char *get_documents_dir(void) { return root; }
const Listing *documents_listing(void) { return &active; }
bool documents_reload(const char **error) {
    free(active.hidden);
    return listing_load(&active, error);
}
const char *ui_text(const char *en, const char *zh, const char *fr) {
    (void)zh; (void)fr;
    return en;
}
void refresh_osscr(void) {}
void wait_no_key_pressed(void) {}
void nconfig_error(const char *error) {
    fprintf(stderr, "%s\n", error);
    abort();
}
int ui_confirm(const char *title, const char *body, const char *first, const char *second) {
    (void)title; (void)body; (void)first; (void)second;
    return confirm;
}
int ui_menu(UiCanvas *canvas, const char *title, const char *const *items, unsigned count, unsigned selected) {
    (void)canvas; (void)title; (void)items;
    assert(selected < count);
    int choice = *choices++;
    assert(choice < (int)count);
    return choice;
}
bool ui_form(const char *title, UiField *fields, unsigned count) {
    (void)title;
    assert(count == 4);
    *fields[0].value = 1;
    *fields[1].value = SORT_MODIFIED;
    *fields[2].value = 1;
    *fields[3].value = !*fields[3].value;
    return edit;
}

static void test_names(void) {
    assert(listing_wrapped("name.txt.tns"));
    assert(listing_wrapped("资料.数据.文本.tns"));
    assert(listing_wrapped("name.abcdefghi.tns"));
    assert(!listing_wrapped("program.tns"));
    assert(!listing_wrapped("raw.txt"));
    assert(!listing_wrapped("name..tns"));
    assert(!listing_wrapped(".config.tns"));
    assert(!listing_wrapped("a.txt.TNS"));
    assert(!listing_wrapped(".tns"));
}

static void test_order(void) {
    const ListingItem a = {.name = "Zed.AAC.tns", .size = UINT_MAX, .modified = 1};
    const ListingItem b = {.name = "alpha.mp3", .size = 1, .modified = UINT_MAX};
    const ListingItem c = {.name = "audio.aac"};
    const ListingItem plain = {.name = "A.tns"};
    const ListingItem wrapped = {.name = "Z.abcdefghi.tns"};
    const ListingItem folder = {.name = "folder.txt", .directory = 1};
    Listing list = {.sort = SORT_NAME};
    assert(listing_compare(&list, &a, &b) > 0);
    list.sort = SORT_TYPE;
    assert(listing_compare(&list, &a, &b) < 0);
    assert(listing_compare(&list, &a, &c) > 0);
    assert(listing_compare(&list, &plain, &b) > 0);
    assert(listing_compare(&list, &wrapped, &b) < 0);
    assert(listing_compare(&list, &a, &a) == 0);
    list.sort = SORT_SIZE;
    assert(listing_compare(&list, &a, &b) > 0);
    list.sort = SORT_MODIFIED;
    assert(listing_compare(&list, &a, &b) < 0);
    list.descending = true;
    assert(listing_compare(&list, &a, &b) > 0);
    assert(listing_compare(&list, &folder, &a) < 0);
    assert(!strcmp(a.name, "Zed.AAC.tns"));
}

static void test_hidden(void) {
    char folder[FILENAME_MAX], file[FILENAME_MAX], neighbor[FILENAME_MAX];
    snprintf(folder, sizeof(folder), "%s/资料/", root);
    snprintf(file, sizeof(file), "%s/资料/# work.txt.tns", root);
    snprintf(neighbor, sizeof(neighbor), "%s/资料2/# work.txt.tns", root);
    assert(!mkdir(folder, 0700));
    FILE *stream = fopen(file, "wb");
    assert(stream && fputs("hello", stream) >= 0 && !fclose(stream));
    const char *error;
    assert(documents_reload(&error));
    confirm = 2;
    listing_toggle(folder);
    assert(!listing_hidden(folder));
    confirm = 1;
    listing_toggle(folder);
    assert(listing_hidden(folder) && listing_hidden(file) && !listing_hidden(neighbor));
    assert(!access(file, F_OK));

    choices = (int[]){0, -1};
    edit = false;
    listing_page(NULL);
    assert(listing_hidden(file));
    edit = true;
    choices = (int[]){0, -1};
    listing_page(NULL);
    assert(documents_reload(&error));
    assert(active.smart && active.sort == SORT_MODIFIED && active.descending && !listing_hidden(file));
    assert(listing_excluded(&active, NCONFIG_TRASH_DIR));
    assert(listing_excluded(&active, NCONFIG_TRASH_DIR "/old.tns"));
    assert(!listing_excluded(&active, NCONFIG_TRASH_DIR "can"));
    listing_toggle(file);
    listing_toggle(folder);
    choices = (int[]){0, -1};
    listing_page(NULL);
    assert(!listing_hidden(folder) && listing_hidden(file));
    choices = (int[]){1, -1};
    listing_page(NULL);
    assert(!listing_hidden(file));
    assert(!unlink(file) && !rmdir(folder));
    free(active.hidden);
}

int main(void) {
    test_names();
    test_order();
    assert(mkdtemp(root) && !chdir(root));
    test_hidden();
    assert(!chdir("/"));
    char error[FILENAME_MAX + 160];
    assert(files_delete(root, error, sizeof(error)));
    return 0;
}
