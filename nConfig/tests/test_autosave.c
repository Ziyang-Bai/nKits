enum { e_snprintf, e_crc32, e_refresh_docbrowser };
#include "../src/autosave.c"

#include <assert.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

static int directory;
static unsigned saves;
static uint32_t seconds;

uint32_t resident_seconds(void) { return seconds; }
bool resident_documents_allowed(void) { return true; }

int resident_open(const char *path, int flags, int mode) {
    assert(!strncmp(path, "/documents/", 11) && flags == O_RDONLY);
    return openat(directory, path + 11, flags, mode);
}

int resident_read(int fd, void *data, unsigned size) { return read(fd, data, size); }
int resident_close(int fd) { return close(fd); }
int resident_errno(void) { return errno; }

static void file(const char *name, const char *content) {
    int fd = openat(directory, name, O_CREAT | O_WRONLY | O_TRUNC, 0600);
    assert(fd >= 0 && write(fd, content, strlen(content)) == (ssize_t)strlen(content));
    assert(!close(fd));
}

static uint32_t checksum(uint32_t sum, const void *data, unsigned size) {
    const unsigned char *p = data;
    while (size--) sum += *p++;
    return sum;
}

static void command(int id) {
    assert(id == 0x1b5c);
    ++saves;
}

int main(void) {
    char root[] = "/tmp/nconfig-autosave-XXXXXX";
    assert(mkdtemp(root));
    directory = open(root, O_RDONLY | O_DIRECTORY);
    assert(directory >= 0);
    assert(!mkdirat(directory, "Notes", 0700));
    file("Notes/Doc001.tns", "*TIMLP1");
    file("Notes/Doc003.tns", "*TIMLP3");
    uint32_t *pcl = mmap((void *)0x11000000, 0x4000, PROT_READ | PROT_WRITE,
                         MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    assert(pcl == (void *)0x11000000);
    uint32_t *doc = pcl + 512, *views = doc + 32, *flags = views + 16;
    uint32_t *frame = pcl + 768;
    struct s_ns_event *key = (void *)(frame + 0x60 / 4);
    uint32_t cmd[400] = {0}, loop[160] = {0};
    Platform os = {.command = cmd, .loop = loop};
    Autosave save = {.os = &os, .root = "/documents/", .format = snprintf,
                     .minutes = 2, .command = command, .checksum = checksum};
    char suggestion[256];
    assert(suggest(&save, "Notes/", suggestion) && !strcmp(suggestion, "Doc002"));
    assert(suggest(&save, "", suggestion) && !strcmp(suggestion, "Doc001"));
    assert(faccessat(directory, "Notes/Doc002.tns", F_OK, 0) && errno == ENOENT);

    cmd[0x630 / 4] = (uintptr_t)(pcl + 1024);
    *(uint32_t **)(pcl + 1024) = pcl;
    loop[0x1c4 / 4] = (uintptr_t)(pcl + 1026);
    pcl[1026] = (uintptr_t)frame;
    loop[0x234 / 4] = frame[-2] = 123;
    pcl[0x6e4 / 4] = (uintptr_t)views;
    views[1] = views[7] = 1;
    pcl[1] = (uintptr_t)doc;
    doc[0x30 / 4] = (uintptr_t)flags;
    strcpy((char *)pcl + 8, "Notes/");
    char *name = (char *)pcl + 0x308;
    doc[4] = 1;
    event(&save, key);
    seconds = 150;
    event(&save, key);
    assert(!saves);

    strcpy(name, "Doc001.tns");
    doc[4] = 0;
    event(&save, key);
    seconds = 300;
    event(&save, key);
    assert(!saves);
    doc[4] = 1;
    event(&save, key);
    seconds = 419;
    event(&save, key);
    assert(!saves && !tick(&save));
    seconds = 420;
    assert(tick(&save) && tick(&save));
    frame[-2] = 456;
    event(&save, key);
    frame[-2] = 123;
    pcl[0x66c / 4] = 1;
    event(&save, key);
    pcl[0x66c / 4] = 0;
    views[7] = 4;
    event(&save, key);
    views[7] = 1;
    key->type = 8;
    event(&save, key);
    assert(!saves);
    key->type = 0;
    ++seconds;
    event(&save, key);
    assert(saves == 1);

    doc[4] = 0;
    event(&save, key);
    doc[4] = 1;
    event(&save, key);
    file("Notes/Doc001.tns", "*TIMLP9");
    seconds += 120;
    event(&save, key);
    assert(saves == 1);
    strcpy(name, "Doc003.tns");
    seconds += 120;
    event(&save, key);
    assert(saves == 1);

    doc[4] = 0;
    event(&save, key);
    doc[4] = 1;
    unsigned char *policy = (unsigned char *)flags;
    policy[0x1d] = policy[0x1e] = 1;
    event(&save, key);
    seconds += 120;
    event(&save, key);
    assert(saves == 1);
    policy[0x1d] = 0;
    event(&save, key);
    assert(!unlinkat(directory, "Notes/Doc003.tns", 0));
    seconds += 120;
    event(&save, key);
    assert(saves == 1);

    assert(!munmap(pcl, 0x4000));
    assert(!unlinkat(directory, "Notes/Doc001.tns", 0));
    assert(!unlinkat(directory, "Notes", AT_REMOVEDIR));
    assert(!close(directory) && !rmdir(root));
    puts("nConfig autosave tests passed");
    return 0;
}
