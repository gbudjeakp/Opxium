// What the tests need from the system and Windows calls something else
#ifndef OPXIUM_TEST_SYSTEM_H
#define OPXIUM_TEST_SYSTEM_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifdef _WIN32
#include <direct.h>
#include <io.h>
#define mkdir(path, mode) _mkdir(path)
#define setenv(name, value, replace) _putenv_s(name, value)
#define unsetenv(name) _putenv_s(name, "")
#endif

// An empty folder for this test; `path` gets its name
static inline int make_temp_dir(char* path, size_t capacity, const char* name) {
#ifdef _WIN32
    const char* tmp = getenv("TEMP");
    snprintf(path, capacity, "%s/%s-XXXXXX", tmp && *tmp ? tmp : ".", name);
    for (char* p = path; *p; p++) if (*p == '\\') *p = '/';
    return _mktemp_s(path, strlen(path) + 1) == 0 && _mkdir(path) == 0;
#else
    const char* tmp = getenv("TMPDIR");
    snprintf(path, capacity, "%s/%s-XXXXXX", tmp && *tmp ? tmp : "/tmp", name);
    return mkdtemp(path) != NULL;
#endif
}

static inline void remove_temp_dir(const char* path) {
    char command[4096];
    snprintf(command, sizeof(command), "rm -rf \"%s\"", path);
    if (system(command) != 0) fprintf(stderr, "warning: could not remove %s\n", path);
}

#endif // OPXIUM_TEST_SYSTEM_H
