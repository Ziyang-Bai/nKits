#define FILE_FAULTS_IMPLEMENTATION
#include "file_faults.h"

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <string.h>

typedef struct {
    FileFault operation;
    char path[FILENAME_MAX];
    unsigned skip, count;
} Fault;

static Fault faults[8];
static size_t fault_count;
static int hits;
static struct {
    FILE *file;
    char path[FILENAME_MAX];
} streams[32];

void fault_reset(void) {
    fault_count = 0;
    hits = 0;
}

void fault_add(FileFault operation, const char *path, unsigned skip, unsigned count) {
    Fault *fault;
    assert(fault_count < sizeof(faults) / sizeof(faults[0]));
    assert(strlen(path) < FILENAME_MAX);
    fault = &faults[fault_count++];
    fault->operation = operation;
    strcpy(fault->path, path);
    fault->skip = skip;
    fault->count = count;
}

int fault_hits(void) { return hits; }

static bool triggered(FileFault operation, const char *path) {
    size_t i;
    for (i = 0; i < fault_count; i++) {
        Fault *fault = &faults[i];
        if (fault->operation != operation || strcmp(fault->path, path) || !fault->count) continue;
        if (fault->skip) { fault->skip--; continue; }
        fault->count--;
        hits++;
        errno = EIO;
        return true;
    }
    return false;
}

static const char *stream_path(FILE *file) {
    size_t i;
    for (i = 0; i < sizeof(streams) / sizeof(streams[0]); i++)
        if (streams[i].file == file) return streams[i].path;
    assert(false);
    return "";
}

FILE *fault_fopen(const char *path, const char *mode) {
    FILE *file;
    size_t i;
    if (triggered(FAULT_OPEN, path)) return NULL;
    file = fopen(path, mode);
    if (!file) return NULL;
    for (i = 0; i < sizeof(streams) / sizeof(streams[0]); i++) {
        if (streams[i].file) continue;
        streams[i].file = file;
        strcpy(streams[i].path, path);
        return file;
    }
    assert(false);
    return file;
}

size_t fault_fread(void *data, size_t size, size_t count, FILE *file) {
    size_t result;
    const char *path = stream_path(file);
    if (triggered(FAULT_READ, path)) return 0;
    result = fread(data, size, count, file);
    if (result && size && triggered(FAULT_CORRUPT, path)) ((unsigned char *)data)[0] ^= 1;
    return result;
}

size_t fault_fwrite(const void *data, size_t size, size_t count, FILE *file) {
    if (triggered(FAULT_WRITE, stream_path(file))) return 0;
    return fwrite(data, size, count, file);
}

int fault_fflush(FILE *file) {
    if (triggered(FAULT_FLUSH, stream_path(file))) return EOF;
    return fflush(file);
}

int fault_fclose(FILE *file) {
    size_t i;
    bool fail = triggered(FAULT_CLOSE, stream_path(file));
    int result;
    for (i = 0; i < sizeof(streams) / sizeof(streams[0]); i++)
        if (streams[i].file == file) streams[i].file = NULL;
    result = fclose(file);
    return fail ? EOF : result;
}

int fault_remove(const char *path) {
    if (triggered(FAULT_REMOVE, path)) return -1;
    return remove(path);
}

int fault_rmdir(const char *path) {
    if (triggered(FAULT_RMDIR, path)) return -1;
    return rmdir(path);
}

int fault_stat(const char *path, struct stat *status) {
    if (triggered(FAULT_STAT, path)) { errno = EACCES; return -1; }
    return stat(path, status);
}

struct dirent *fault_readdir(DIR *stream) {
    if (triggered(FAULT_READDIR, "")) return NULL;
    return readdir(stream);
}

int fault_closedir(DIR *stream) {
    bool fail = triggered(FAULT_CLOSEDIR, "");
    int result = closedir(stream);
    return fail ? -1 : result;
}
