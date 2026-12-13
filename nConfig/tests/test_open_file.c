#include "open_file.h"
#include "files.h"
#include "resident.h"

#include <assert.h>
#include <libndls.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char root[] = "/tmp/nconfig-open-XXXXXX";
static const char *document, *expected, *broken;
static int status;

const char *get_documents_dir(void) { return root; }

static int execute(const char *path, int argc, char *argv[]) {
    if (document) assert(argc == 1 && argv && !strcmp(argv[0], document));
    else assert(!argc && !argv);
    assert(!strncmp(path, root, strlen(root)) && path[strlen(root)] == '/');
    const char *program = path + strlen(root) + 1;
    if (broken) {
        assert(!strcmp(program, broken));
        broken = NULL;
        return 0xDEAD;
    }
    assert(expected && !strcmp(program, expected));
    expected = NULL;
    if (argc) argv[0][0] = '\0';
    return status;
}

ResidentLoader resident_document_loader(void) {
    return execute;
}

static void check(const char *path, const char *program) {
    char full[FILENAME_MAX + 1];
    if (!strncmp(path, "/documents/", 11)) {
        snprintf(full, sizeof(full), "%s%s", root, path + 10);
        path = full;
    }
    document = path;
    expected = program;
    assert(open_file(path) == (program != NULL));
    assert(!expected && !broken);
}

static void write_file(const char *name, const char *text) {
    FILE *file = fopen(name, "wb");
    assert(file && fputs(text, file) >= 0 && !fclose(file));
}

int main(void) {
    char cwd[FILENAME_MAX], error[FILENAME_MAX + 160];
    assert(getcwd(cwd, sizeof(cwd)) && mkdtemp(root) && !chdir(root));
    assert(!mkdir("nedit.tns", 0700));
    check("/documents/a.txt", NULL);
    assert(!mkdir("Apps", 0700));
    write_file("Apps/nedit.tns", "Zehn");
    check("/documents/README", "Apps/nedit.tns");
    write_file("nhex.tns", "bFLT");
    check("/documents/a.TXT", "Apps/nedit.tns");
    check("/documents/a.txt/README", "nhex.tns");
    check("/documents/数据.bin", "nhex.tns");

    write_file("Apps/ndless.cfg.tns", "ext.TxT = reader # keep\r\next.TxT=nhex\n"
               "ext.txt=missing\next.bin=nedit\next.12345678=reader\next.123456789=reader\n");
    assert(!mkdir("Tools", 0700));
    for (int i = 0; i < 130; ++i) {
        char name[32];
        snprintf(name, sizeof(name), "Tools/%03d", i);
        write_file(name, "");
    }
    write_file("Tools/reader.tns", "Zehn");
    check("/documents/a.b/书 1.bin.TxT", "Tools/reader.tns");
    check("/documents/a.txt", "Apps/nedit.tns");
    check("/documents/a.bin", "Apps/nedit.tns");
    check("/documents/a.12345678", "Tools/reader.tns");
    check("/documents/a.123456789", "nhex.tns");
    broken = "Tools/reader.tns";
    check("/documents/a.TxT", "Apps/nedit.tns");
    status = 0xBEEF;
    check("/documents/a.TxT", "Tools/reader.tns");
    status = 1;
    check("/documents/a.TxT", "Tools/reader.tns");

    write_file("Apps/ndless.cfg.tns", "ext.TxT=../Tools/reader\next.bin=reader.tns\n");
    write_file("Tools/reader.tns.tns", "Zehn");
    check("/documents/a.TxT", "Apps/nedit.tns");
    check("/documents/a.bin", "nhex.tns");
    char long_path[FILENAME_MAX + 1];
    memset(long_path, 'x', FILENAME_MAX);
    memcpy(long_path, root, strlen(root));
    long_path[strlen(root)] = '/';
    long_path[FILENAME_MAX] = '\0';
    check(long_path, NULL);
    long_path[FILENAME_MAX - 1] = '\0';
    check(long_path, "nhex.tns");
    write_file("课件.tns", "*TIMLP0700");
    check("/documents/课件.tns", NULL);
    check("/documents/课件.txt.tns", NULL);
    check("/documents/../hidden.bin", NULL);
    check("relative.txt", NULL);

    char program[FILENAME_MAX], file[FILENAME_MAX];
    snprintf(program, sizeof(program), "%s/Tools/reader.tns", root);
    snprintf(file, sizeof(file), "%s/课件.tns", root);
    document = file;
    expected = "Apps/nedit.tns";
    assert(open_program("nedit.tns", file) && !expected);
    assert(strstr(file, "课件.tns"));
    assert(!open_program("missing.tns", file));
    assert(!open_program("Tools/reader.tns", file));
    assert(!open_program("reader.tns", "/hidden/file"));
    assert(!open_program("", file));
    broken = "Tools/reader.tns";
    assert(!open_program(program, file) && !broken);
    document = NULL;
    expected = "Tools/reader.tns";
    assert(open_program(program, "") && !expected);
    expected = "Tools/reader.tns";
    assert(open_program("reader.tns", NULL) && !expected);
    assert(!open_program(file, NULL));
    assert(!open_program("课件.tns", NULL));
    assert(!open_program("/hidden/app.tns", NULL));
    snprintf(program, sizeof(program), "%s/Apps/../Tools/reader.tns", root);
    assert(!open_program(program, NULL));
    assert(!open_program(NULL, file));
    assert(!unlink("Apps/nedit.tns"));
    broken = "nhex.tns";
    check("/documents/no-extension", NULL);
    assert(!chdir(cwd) && files_delete(root, error, sizeof(error)));
    puts("nConfig file opening tests passed");
    return 0;
}
