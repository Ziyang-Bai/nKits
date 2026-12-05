#include "clock.h"
#include "browser.h"
#include "config_path.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void write_file(const char *path, const unsigned char *data) {
    FILE *file = fopen(path, "wb");
    assert(file);
    assert(fwrite(data, 1, CLOCK_CONFIG_SIZE, file) == CLOCK_CONFIG_SIZE);
    assert(!fclose(file));
}

static void read_file(const char *path, unsigned char *data) {
    FILE *file = fopen(path, "rb");
    assert(file);
    assert(fread(data, 1, CLOCK_CONFIG_SIZE, file) == CLOCK_CONFIG_SIZE);
    assert(fgetc(file) == EOF && !ferror(file));
    assert(!fclose(file));
}

int main(void) {
    char root[] = "/tmp/nclock-config-XXXXXX";
    char legacy[512], path[512], diagnostic[512], original[512], directory[512];
    unsigned char data[CLOCK_CONFIG_SIZE], saved[CLOCK_CONFIG_SIZE];
    Clock clock, decoded;
    assert(mkdtemp(root));
    assert(getcwd(original, sizeof(original)));
    clock_defaults(&clock);
    clock.check_time = false;
    clock.hour12 = true;
    assert(clock_start(&clock, 100, 900));
    clock_encode(&clock, 100, data);
    assert(browser_join_path(legacy, sizeof(legacy), root, "nclock.cfg"));
    write_file(legacy, data);
    assert(config_path(path, sizeof(path), root, "nclock.cfg", legacy));
    assert(access(legacy, F_OK) == -1);
    assert(chdir(root) == 0);
    read_file(path, saved);
    assert(!memcmp(data, saved, sizeof(data)));
    assert(clock_decode(&decoded, 100, saved, sizeof(saved)));
    assert(decoded.hour12 && !decoded.check_time && clock_remaining(&decoded, 100) == 900);

    assert(browser_join_path(legacy, sizeof(legacy), root, "nclock-diag.cfg.tns"));
    clock_stop(&clock);
    clock_encode(&clock, 100, data);
    write_file(legacy, data);
    assert(config_path(diagnostic, sizeof(diagnostic), root, "nclock-diag.cfg.tns", legacy));
    assert(access(legacy, F_OK) == -1);
    write_file(diagnostic, data);
    read_file(path, saved);
    assert(clock_decode(&decoded, 100, saved, sizeof(saved)));
    assert(clock_remaining(&decoded, 100) == 900);
    read_file(diagnostic, saved);
    assert(clock_decode(&decoded, 100, saved, sizeof(saved)) && !decoded.countdown);

    assert(chdir(original) == 0);
    assert(!remove(path));
    assert(!remove(diagnostic));
    assert(browser_join_path(directory, sizeof(directory), root, "ndless/nkits"));
    assert(!rmdir(directory));
    assert(browser_join_path(directory, sizeof(directory), root, "ndless"));
    assert(!rmdir(directory));
    assert(!rmdir(root));
    return 0;
}
