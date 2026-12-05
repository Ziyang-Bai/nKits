#include "startup.h"
#include "browser.h"

#include <string.h>

static bool fail(Startup *startup, const char *message, const char *path) {
    snprintf(startup->error, sizeof(startup->error), "%s: %s", message, path);
    return false;
}

static bool normalize(char *output, const char *path) {
    size_t length = strlen(path);
    if (!length || path[0] != '/' || length >= FILENAME_MAX || !files_within(path, "/"))
        return false;
    memcpy(output, path, length + 1);
    while (length > 1 && output[length - 1] == '/') output[--length] = '\0';
    return true;
}

bool startup_init(Startup *startup, const char *documents, const char *self) {
    char ndless[FILENAME_MAX];
    memset(startup, 0, sizeof(*startup));
    if (!normalize(startup->documents, documents)) return fail(startup, "Invalid documents path", documents);
    if (!normalize(startup->self, self)) return fail(startup, "Invalid program path", self);
    if (!browser_join_path(ndless, sizeof(ndless), startup->documents, "ndless") ||
        !browser_join_path(startup->active, sizeof(startup->active), ndless, "startup") ||
        !browser_join_path(startup->disabled, sizeof(startup->disabled), ndless, "startup-disabled"))
        return fail(startup, "Path too long", documents);
    return true;
}

bool startup_protected(const Startup *startup, const char *path) {
    return !files_within(path, startup->documents) ||
           files_within(startup->documents, path) ||
           files_within(startup->active, path) ||
           files_within(startup->disabled, path) ||
           files_within(startup->self, path);
}

static bool managed(const Startup *startup, const char *path) {
    return files_within(path, startup->active) || files_within(path, startup->disabled);
}

static bool source_allowed(Startup *startup, const char *source, bool require_managed) {
    if (startup_protected(startup, source)) return fail(startup, "Protected path", source);
    if (require_managed && !managed(startup, source)) return fail(startup, "Not a startup item", source);
    return true;
}

static FilesResult move_to(Startup *startup, const char *source, const char *destination) {
    char parent[FILENAME_MAX], *slash;
    bool exists;
    if (files_within(destination, source)) {
        fail(startup, "Destination is inside source", destination);
        return FILES_FAILED;
    }
    if (!files_exists(destination, &exists, startup->error, sizeof(startup->error))) return FILES_FAILED;
    if (exists) { fail(startup, "Destination exists", destination); return FILES_FAILED; }
    strcpy(parent, destination);
    slash = strrchr(parent, '/');
    if (slash == parent) slash[1] = '\0';
    else *slash = '\0';
    if (!files_mkdirs(parent, startup->error, sizeof(startup->error))) return FILES_FAILED;
    return files_move(source, destination, startup->error, sizeof(startup->error));
}

static bool destination_path(Startup *startup, char *destination, const char *directory,
                             const char *source) {
    char normalized[FILENAME_MAX];
    const char *name;
    if (!normalize(normalized, source)) return fail(startup, "Invalid source path", source);
    name = strrchr(normalized, '/');
    if (!browser_join_path(destination, FILENAME_MAX, directory, name + 1))
        return fail(startup, "Path too long", directory);
    return true;
}

FilesResult startup_add(Startup *startup, const char *source, const char *active_directory) {
    char destination[FILENAME_MAX];
    startup->error[0] = '\0';
    if (!source_allowed(startup, source, false)) return FILES_FAILED;
    if (!files_within(active_directory, startup->active)) {
        fail(startup, "Not an active startup directory", active_directory);
        return FILES_FAILED;
    }
    if (!destination_path(startup, destination, active_directory, source)) return FILES_FAILED;
    return move_to(startup, source, destination);
}

FilesResult startup_toggle(Startup *startup, const char *source) {
    char normalized[FILENAME_MAX], destination[FILENAME_MAX];
    const char *from, *to;
    startup->error[0] = '\0';
    if (!source_allowed(startup, source, true) || !normalize(normalized, source)) return FILES_FAILED;
    if (files_within(normalized, startup->active)) {
        from = startup->active;
        to = startup->disabled;
    } else {
        from = startup->disabled;
        to = startup->active;
    }
    if (!browser_join_path(destination, sizeof(destination), to, normalized + strlen(from) + 1)) {
        fail(startup, "Path too long", source);
        return FILES_FAILED;
    }
    return move_to(startup, normalized, destination);
}

FilesResult startup_out(Startup *startup, const char *source, const char *directory) {
    char destination[FILENAME_MAX];
    startup->error[0] = '\0';
    if (!source_allowed(startup, source, true)) return FILES_FAILED;
    if (!files_within(directory, startup->documents) || managed(startup, directory)) {
        fail(startup, "Choose a directory outside startup", directory);
        return FILES_FAILED;
    }
    if (!destination_path(startup, destination, directory, source)) return FILES_FAILED;
    return move_to(startup, source, destination);
}

bool startup_delete(Startup *startup, const char *path) {
    startup->error[0] = '\0';
    if (!source_allowed(startup, path, true)) return false;
    return files_delete(path, startup->error, sizeof(startup->error));
}
