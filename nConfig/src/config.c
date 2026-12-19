#include "config.h"
#include "files.h"

#include <ctype.h>
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static bool fail(Config *cfg, const char *message) {
    snprintf(cfg->error, sizeof(cfg->error), "%s: %s", message, cfg->path);
    return false;
}

static size_t scan(const char *text, size_t length, ConfigEntry *entries) {
    size_t pos = 0, count = 0;
    while (pos < length) {
        size_t start = pos, stop, end, comment = SIZE_MAX;
        size_t equal, key, key_end, value, value_end;
        while (pos < length && text[pos] != '#' && text[pos] != '\r' && text[pos] != '\n') ++pos;
        stop = pos;
        if (pos < length && text[pos] == '#') {
            comment = pos;
            while (pos < length && text[pos] != '\n') ++pos;
        }
        if (pos < length) ++pos;
        if (comment == SIZE_MAX && stop < length && text[stop] == '\r' &&
            pos < length && text[pos] == '\n') ++pos;
        end = pos;
        equal = start;
        while (equal < stop && text[equal] != '=') ++equal;
        if (equal == stop) continue;
        key = start;
        while (key < equal && text[key] == ' ') ++key;
        key_end = key;
        while (key_end < equal && text[key_end] != ' ') ++key_end;
        if (key == key_end) continue;
        value = equal + 1;
        while (value < stop && text[value] == ' ') ++value;
        value_end = value;
        while (value_end < stop && text[value_end] != ' ') ++value_end;
        if (entries) {
            entries[count] = (ConfigEntry){key, key_end - key, value, value_end - value,
                                           start, end, comment};
        }
        ++count;
    }
    return count;
}

static bool parse(Config *cfg, char *text, size_t length, ConfigEntry **entries,
                  size_t *count, size_t *effective_count, bool *readonly) {
    const char *nul = memchr(text, '\0', length);
    size_t parsed_length = nul ? (size_t)(nul - text) : length;
    size_t i, limit = 1;
    bool overflow = false;
    *entries = NULL;
    *count = scan(text, parsed_length, NULL);
    if (*count > SIZE_MAX / sizeof(**entries)) return fail(cfg, "Configuration index too large");
    if (*count) {
        *entries = malloc(*count * sizeof(**entries));
        if (!*entries) return fail(cfg, "Out of memory");
        scan(text, parsed_length, *entries);
    }
    /* The SDK sizes its offset table from LF, even though CR also separates pairs. */
    for (i = 0; i < parsed_length; ++i) {
        if (text[i] == '\n') ++limit;
    }
    *effective_count = *count < limit ? *count : limit;
    for (i = 0; i < *effective_count; ++i) {
        if ((*entries)[i].key > USHRT_MAX || (*entries)[i].value > USHRT_MAX) overflow = true;
    }
    *readonly = nul || overflow;
    if (nul) fail(cfg, "Configuration contains NUL bytes; read only");
    else if (overflow) fail(cfg, "Configuration offsets exceed SDK 16-bit range; read only");
    return true;
}

bool config_load(Config *cfg, const char *path) {
    memset(cfg, 0, sizeof(*cfg));
    if (strlen(path) >= sizeof(cfg->path)) {
        snprintf(cfg->error, sizeof(cfg->error), "Configuration path too long: %s", path);
        return false;
    }
    strcpy(cfg->path, path);
    if (!files_read(path, &cfg->text, &cfg->length, &cfg->exists, cfg->error, sizeof(cfg->error)))
        return false;
    cfg->original = cfg->text;
    cfg->original_length = cfg->length;
    return parse(cfg, cfg->text, cfg->length, &cfg->entries, &cfg->count,
                 &cfg->effective_count, &cfg->readonly);
}

void config_free(Config *cfg) {
    if (cfg->text != cfg->original) free(cfg->text);
    free(cfg->original);
    free(cfg->entries);
    memset(cfg, 0, sizeof(*cfg));
}

static bool matches(const Config *cfg, const ConfigEntry *entry, const char *key, size_t length) {
    return entry->key_length == length && !memcmp(cfg->text + entry->key, key, length);
}

bool config_get(const Config *cfg, const char *key, const char **value, size_t *length) {
    size_t key_length = strlen(key), i;
    for (i = 0; i < cfg->effective_count; ++i) {
        const ConfigEntry *entry = &cfg->entries[i];
        if (matches(cfg, entry, key, key_length)) {
            *value = cfg->text + entry->value;
            *length = entry->value_length;
            return true;
        }
    }
    return false;
}

bool config_key_valid(const char *key) {
    return key[0] && !strpbrk(key, "= #\r\n");
}

bool config_value_valid(const char *value) {
    return !strpbrk(value, " #\r\n");
}

bool config_extension_valid(const char *ext) {
    size_t length = strlen(ext), i;
    if (!length || length > 8) return false;
    for (i = 0; i < length; ++i) {
        unsigned char c = (unsigned char)ext[i];
        if (isspace(c) || strchr("/\\.=#", c)) return false;
    }
    return true;
}

bool config_program_valid(const char *name) {
    size_t length = strlen(name);
    return length && config_value_valid(name) && !strpbrk(name, "/\\") &&
           strcmp(name, ".") && strcmp(name, "..") &&
           !(length >= 4 && !strcmp(name + length - 4, ".tns"));
}

static bool candidate(Config *cfg, char *text, size_t length) {
    ConfigEntry *entries;
    size_t count, effective_count;
    bool readonly;
    if (!parse(cfg, text, length, &entries, &count, &effective_count, &readonly)) {
        free(text);
        return false;
    }
    if (readonly) {
        free(entries);
        free(text);
        return false;
    }
    if (cfg->text != cfg->original) free(cfg->text);
    free(cfg->entries);
    cfg->text = text;
    cfg->length = length;
    cfg->entries = entries;
    cfg->count = count;
    cfg->effective_count = effective_count;
    cfg->error[0] = '\0';
    return true;
}

bool config_set(Config *cfg, const char *key, const char *value) {
    size_t key_length = strlen(key), value_length = strlen(value), i;
    size_t at = cfg->length, removed = 0, added, length;
    const char *newline = "\n";
    size_t newline_length = 1, separator = 0;
    bool found = false;
    char *text;
    if (cfg->readonly) return false;
    if (!cfg->text) return fail(cfg, "Configuration not loaded");
    if (!config_key_valid(key)) return fail(cfg, "Invalid configuration key");
    if (!config_value_valid(value)) return fail(cfg, "Invalid configuration value");
    for (i = 0; i < cfg->count; ++i) {
        const ConfigEntry *entry = &cfg->entries[i];
        if (matches(cfg, entry, key, key_length)) {
            at = entry->value;
            removed = entry->value_length;
            found = true;
            break;
        }
    }
    if (found) {
        if (removed == value_length && !memcmp(cfg->text + at, value, value_length)) {
            cfg->error[0] = '\0';
            return true;
        }
        added = value_length;
    } else {
        const char *lf = memchr(cfg->text, '\n', cfg->length);
        if (lf && lf > cfg->text && lf[-1] == '\r') {
            newline = "\r\n";
            newline_length = 2;
        }
        if (cfg->length && cfg->text[cfg->length - 1] != '\n')
            separator = newline_length;
        if (key_length > SIZE_MAX - value_length - 1 - newline_length - separator)
            return fail(cfg, "Configuration too large");
        added = separator + key_length + 1 + value_length + newline_length;
    }
    if (added >= SIZE_MAX - (cfg->length - removed)) return fail(cfg, "Configuration too large");
    length = cfg->length - removed + added;
    text = malloc(length + 1);
    if (!text) return fail(cfg, "Out of memory");
    memcpy(text, cfg->text, at);
    if (found) {
        memcpy(text + at, value, value_length);
        memcpy(text + at + value_length, cfg->text + at + removed, cfg->length - at - removed);
    } else {
        size_t pos = at;
        memcpy(text + pos, newline, separator);
        pos += separator;
        memcpy(text + pos, key, key_length);
        pos += key_length;
        text[pos++] = '=';
        memcpy(text + pos, value, value_length);
        pos += value_length;
        memcpy(text + pos, newline, newline_length);
    }
    text[length] = '\0';
    return candidate(cfg, text, length);
}

bool config_remove(Config *cfg, const char *key) {
    size_t key_length = strlen(key), i, removed = 0, pos = 0, from = 0;
    char *text;
    if (cfg->readonly) return false;
    if (!cfg->text) return fail(cfg, "Configuration not loaded");
    for (i = 0; i < cfg->count; ++i) {
        const ConfigEntry *entry = &cfg->entries[i];
        if (matches(cfg, entry, key, key_length))
            removed += (entry->comment == SIZE_MAX ? entry->end : entry->comment) - entry->start;
    }
    if (!removed) {
        cfg->error[0] = '\0';
        return true;
    }
    text = malloc(cfg->length - removed + 1);
    if (!text) return fail(cfg, "Out of memory");
    for (i = 0; i < cfg->count; ++i) {
        const ConfigEntry *entry = &cfg->entries[i];
        if (!matches(cfg, entry, key, key_length)) continue;
        memcpy(text + pos, cfg->text + from, entry->start - from);
        pos += entry->start - from;
        from = entry->comment == SIZE_MAX ? entry->end : entry->comment;
    }
    memcpy(text + pos, cfg->text + from, cfg->length - from);
    pos += cfg->length - from;
    text[pos] = '\0';
    return candidate(cfg, text, pos);
}

static bool unchanged(Config *cfg, bool expected, const char *text, size_t size) {
    char *disk;
    size_t length;
    bool exists;
    if (!files_read(cfg->path, &disk, &length, &exists, cfg->error, sizeof(cfg->error))) return false;
    bool same = exists == expected && length == size && !memcmp(disk, text, length);
    free(disk);
    return same || fail(cfg, "Configuration changed on disk; reload before saving");
}

bool config_write(Config *cfg) {
    if (cfg->readonly) return false;
    if (!cfg->text) return fail(cfg, "Configuration not loaded");
    return unchanged(cfg, cfg->exists, cfg->original, cfg->original_length) &&
        files_save(cfg->path, cfg->text, cfg->length, cfg->error, sizeof(cfg->error));
}

bool config_restore(Config *cfg) {
    if (cfg->exists && cfg->text == cfg->original) return true;
    if (!unchanged(cfg, true, cfg->text, cfg->length)) return false;
    if (!cfg->exists) return !remove(cfg->path) || fail(cfg, "Cannot delete file");
    return files_save(cfg->path, cfg->original, cfg->original_length, cfg->error, sizeof(cfg->error));
}

bool config_save(Config *cfg) {
    if (!config_write(cfg)) return false;
    if (cfg->original != cfg->text) free(cfg->original);
    cfg->original = cfg->text;
    cfg->original_length = cfg->length;
    cfg->exists = true;
    return true;
}
