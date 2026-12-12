#include "config_path.h"
#include "browser.h"

#include <errno.h>
#include <stdio.h>
#include <sys/stat.h>
#include <string.h>

const char *config_documents(const char *documents) {
    if (documents && (!strcmp(documents, "/") || !strcmp(documents, "/documents/") ||
                      !strcmp(documents, "/documents"))) return "/documents";
    return documents;
}

static bool make_directory(const char *path) {
    struct stat status;
    if (!stat(path, &status)) {
        if (S_ISDIR(status.st_mode)) return true;
        errno = ENOTDIR;
        return false;
    }
    return errno == ENOENT && !mkdir(path, 0777);
}

bool config_path(char *output, size_t capacity, const char *documents,
                 const char *name, const char *legacy) {
    struct stat status;
    if (!capacity) { errno = ENAMETOOLONG; return false; }
    output[0] = '\0';
    if (!documents || !*documents) { errno = ENOENT; return false; }
    char ndless[capacity], directory[capacity];
    if (!browser_join_path(ndless, capacity, documents, "ndless") ||
        !browser_join_path(directory, capacity, ndless, "nkits") ||
        !browser_join_path(output, capacity, directory, name)) {
        errno = ENAMETOOLONG;
        goto failed;
    }
    if (!stat(output, &status)) return true;
    if (errno != ENOENT || !make_directory(ndless) || !make_directory(directory)) goto failed;
    if (legacy) {
        if (!stat(legacy, &status)) {
            if (!S_ISREG(status.st_mode)) { errno = EISDIR; goto failed; }
            if (rename(legacy, output)) goto failed;
        } else if (errno != ENOENT) goto failed;
    }
    return true;

failed:
    output[0] = '\0';
    return false;
}
