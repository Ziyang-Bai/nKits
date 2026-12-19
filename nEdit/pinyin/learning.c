#include "learning.h"
#include "../src/utf8.h"
#include "../../common/config_path.h"
#include "../../common/resident.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static PinyinLearning local;
PinyinLearning *pinyin_learning = &local;

/* Only dictionary characters and combinations of them enter the log. */
static bool valid(const PinyinLearned *word) {
    const char *key = word->phrase.key, *text = word->phrase.text;
    if (!*key || !memchr(key, 0, sizeof(word->phrase.key)) ||
        !*text || !memchr(text, 0, sizeof(word->phrase.text))) return false;
    size_t length = strlen(key);
    if (word->boundaries >> (length - 1) || strlen(text) > length * 3) return false;
    for (size_t i = 0; i < length; ++i)
        if (key[i] < 'a' || key[i] > 'z') return false;
    length = strlen(text);
    for (size_t i = 0; i < length; i += 3) {
        uint32_t value;
        if (decode_utf8((const uint8_t *)text + i, length - i, &value) != 3 ||
            value < 0x4e00 || value > 0x9fff) return false;
    }
    return true;
}

void pinyin_forget(PinyinLearning *learning, unsigned index) {
    --learning->count;
    memmove(learning->items + index, learning->items + index + 1,
            (learning->count - index) * sizeof(*learning->items));
}

static bool remember(PinyinLearning *learning, const PinyinLearned *word) {
    bool first = true;
    unsigned remove = learning->count;
    for (unsigned i = learning->count; i; --i) {
        const PinyinLearned *old = &learning->items[i - 1];
        if (strcmp(old->phrase.key, word->phrase.key)) continue;
        if (old->options == word->options && old->boundaries == word->boundaries &&
            !strcmp(old->phrase.text, word->phrase.text)) {
            if (first) return false;
            remove = i - 1;
            break;
        }
        first = false;
    }
    if (remove == PINYIN_PHRASE_LIMIT) remove = 0;
    if (remove < learning->count) pinyin_forget(learning, remove);
    learning->items[learning->count++] = *word;
    return true;
}

static bool sidecar(char *output, const char *path, size_t length, const char *suffix) {
    if (length + strlen(suffix) >= FILENAME_MAX) return false;
    memcpy(output, path, length);
    strcpy(output + length, suffix);
    return true;
}

/* Load in the foreground, including when refreshing a different resident image. */
void pinyin_learning_load(PinyinLearning *learning, const char *documents, bool resident) {
    learning->count = learning->records = 0;
    learning->resident = resident;
    if (!config_path(learning->path, sizeof(learning->path), config_documents(documents),
                     PINYIN_LEARNING_FILE, NULL)) return;
    FILE *file = fopen(learning->path, "rb");
    if (!file && errno == ENOENT) {
        /* Both install and rollback may have failed. A present log always wins. */
        char backup[FILENAME_MAX];
        struct stat status;
        if (!sidecar(backup, learning->path, strlen(learning->path), ".bak")) return;
        if (stat(backup, &status)) {
            if (errno == ENOENT) return;
        } else if (S_ISREG(status.st_mode) && !rename(backup, learning->path)) {
            file = fopen(learning->path, "rb");
        }
    }
    if (!file) {
        learning->path[0] = 0;
        return;
    }
    PinyinLearned word;
    size_t size;
    while ((size = fread(&word, 1, sizeof(word), file)) == sizeof(word)) {
        ++learning->records;
        if (valid(&word)) remember(learning, &word);
        if (learning->records == 2 * PINYIN_PHRASE_LIMIT) break;
    }
    if (size) learning->records = 2 * PINYIN_PHRASE_LIMIT;
    bool failed = ferror(file);
    if (fclose(file) || failed) learning->path[0] = 0;
}

static bool write_words(int fd, const PinyinLearned *words, unsigned count, bool native) {
    const char *data = (const char *)words;
    unsigned left = count * sizeof(*words);
    while (left) {
        int n = native ? resident_write(fd, data, left) : write(fd, data, left);
        if (n <= 0) break;
        data += n;
        left -= (unsigned)n;
    }
    return !(native ? resident_close(fd) : close(fd)) && !left;
}

static bool compact_log(PinyinLearning *learning, bool native) {
    const char *path = learning->path;
    size_t length = strlen(path);
    char temporary[length + sizeof(".tmp")], backup[length + sizeof(".bak")];
    if (!sidecar(temporary, path, length, ".tmp") || !sidecar(backup, path, length, ".bak")) return false;

    /* SDK _open reverses O_EXCL. REL supports exclusive creation and no-replace rename. */
    if (!native) {
        struct stat status;
        if (!stat(temporary, &status) || errno != ENOENT ||
            !stat(backup, &status) || errno != ENOENT) return false;
    }
    int fd = native ? resident_open(temporary, O_WRONLY | O_CREAT | O_EXCL, 0600) :
                      open(temporary, O_WRONLY | O_CREAT, 0600);
    if (fd < 0) return false;
    int (*move)(const char *, const char *) = native ? resident_rename : rename;
    int (*discard)(const char *) = native ? resident_remove : unlink;
    if (write_words(fd, learning->items, learning->count, native) && !move(path, backup)) {
        if (!move(temporary, path)) {
            discard(backup);
            return true;
        }
        if (move(backup, path)) learning->path[0] = 0;
    }
    discard(temporary);
    return false;
}

void pinyin_learn(const PinyinLearned *word) {
    PinyinLearning *learning = pinyin_learning;
    bool compact = learning->records >= 2 * PINYIN_PHRASE_LIMIT;
    if ((!remember(learning, word) && !compact) || !learning->path[0]) return;
    /* A foreground module can borrow the resident cache while using SDK I/O. */
    bool native = learning == &local && learning->resident;
    if (compact) {
        if (compact_log(learning, native)) learning->records = learning->count;
        return;
    }
    int flags = O_WRONLY | O_CREAT | O_APPEND;
    int fd = native ? resident_open(learning->path, flags, 0600) : open(learning->path, flags, 0600);
    if (fd < 0) return;
    if (write_words(fd, word, 1, native)) ++learning->records;
    else learning->records = 2 * PINYIN_PHRASE_LIMIT;
}
