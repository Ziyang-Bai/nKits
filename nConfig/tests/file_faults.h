#ifndef NCONFIG_TEST_FILE_FAULTS_H
#define NCONFIG_TEST_FILE_FAULTS_H

#include <dirent.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

typedef enum {
    FAULT_OPEN, FAULT_READ, FAULT_WRITE, FAULT_FLUSH, FAULT_CLOSE,
    FAULT_REMOVE, FAULT_RMDIR, FAULT_STAT, FAULT_READDIR, FAULT_CLOSEDIR,
    FAULT_CORRUPT
} FileFault;

void fault_reset(void);
void fault_add(FileFault operation, const char *path, unsigned skip, unsigned count);
int fault_hits(void);
FILE *fault_fopen(const char *path, const char *mode);
size_t fault_fread(void *data, size_t size, size_t count, FILE *file);
size_t fault_fwrite(const void *data, size_t size, size_t count, FILE *file);
int fault_fflush(FILE *file);
int fault_fclose(FILE *file);
int fault_remove(const char *path);
int fault_rmdir(const char *path);
int fault_stat(const char *path, struct stat *status);
struct dirent *fault_readdir(DIR *stream);
int fault_closedir(DIR *stream);

#ifndef FILE_FAULTS_IMPLEMENTATION
#define fopen fault_fopen
#define fread fault_fread
#define fwrite fault_fwrite
#define fflush fault_fflush
#define fclose fault_fclose
#define remove fault_remove
#define rmdir fault_rmdir
#define stat(path, status) fault_stat(path, status)
#define readdir fault_readdir
#define closedir fault_closedir
#endif

#endif
