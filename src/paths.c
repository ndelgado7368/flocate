#define _XOPEN_SOURCE 700
#include "paths.h"
#include "output.h"
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

static char *join(const char *directory, const char *name)
{
    size_t size = strlen(directory) + strlen(name) + 2;
    char *path = malloc(size);
    if (!path)
        exit(1);
    snprintf(path, size, "%s/%s", directory, name);
    return path;
}

static const char *home(void)
{
    const char *path = getenv("HOME");
    if (!path || !*path) {
        fprintf(stderr, "flocate: set HOME or provide a database path\n");
        exit(1);
    }
    return path;
}

static char *named_directory(int create)
{
    char *path = join(home(), ".local/share/flocate");
    if (!create)
        return path;

    for (char *end = path + strlen(home()) + 1; ; end++) {
        if (*end && *end != '/')
            continue;
        char separator = *end;
        *end = 0;
        if (mkdir(path, 0700) && errno != EEXIST) {
            perror(path);
            exit(1);
        }
        if (!separator)
            return path;
        *end = separator;
    }
}

static int has_db_suffix(const char *name)
{
    size_t length = strlen(name);
    return length >= 3 && !strcmp(name + length - 3, ".db");
}

int list_databases(void)
{
    char *path = named_directory(0);
    DIR *directory = opendir(path);
    if (!directory && errno != ENOENT) {
        perror(path);
        free(path);
        return 1;
    }
    free(path);
    if (!directory)
        return 0;

    struct dirent *entry;
    while ((entry = readdir(directory))) {
        const char *name = entry->d_name;
        if (!has_db_suffix(name))
            continue;
        entry->d_name[strlen(name) - 3] = 0;
        if (mode == HUMAN)
            puts(name);
        else {
            begin_record("database", NULL);
            string_field("name", name);
            end_record();
        }
    }
    closedir(directory);
    return 0;
}

static char *project_path(void)
{
    char *directory = realpath(".", NULL);
    if (!directory) {
        perror(".");
        exit(1);
    }
    for (;;) {
        char *path = join(directory, ".flocate.db");
        struct stat info;
        if (!lstat(path, &info)) {
            free(directory);
            return path;
        }
        if (errno != ENOENT) {
            perror(path);
            exit(1);
        }
        free(path);
        char *slash = strrchr(directory, '/');
        if (!slash || !strcmp(directory, "/"))
            break;
        if (slash == directory)
            directory[1] = 0;
        else
            *slash = 0;
    }
    free(directory);
    return NULL;
}

char *database_path(const char *selection, int global, int create, const char *fallback)
{
    if (selection) {
        if (strchr(selection, '/') || has_db_suffix(selection))
            return strdup(selection);
        char *directory = named_directory(create);
        char *name = malloc(strlen(selection) + 4);
        if (!name)
            exit(1);
        sprintf(name, "%s.db", selection);
        char *path = join(directory, name);
        free(name);
        free(directory);
        return path;
    }
    if (!global) {
        const char *override = getenv("FLOCATE_DB");
        if (override && *override)
            return strdup(override);
        char *project = project_path();
        if (project && fallback) {
            char *personal = join(home(), ".flocate.db");
            if (!strcmp(project, personal)) {
                free(project);
                project = NULL;
            }
            free(personal);
        }
        if (project)
            return project;
        if (fallback)
            return database_path(fallback, 0, create, NULL);
    }
    return join(home(), ".flocate.db");
}

int accepts_path(const char *path, const char *extensions)
{
    if (!extensions)
        return 1;
    const char *dot = strrchr(path, '.');
    if (!dot || strchr(dot, '/'))
        return 0;
    const char *suffix = dot + 1;
    while (*extensions) {
        if (*extensions == '.')
            extensions++;
        size_t length = strcspn(extensions, ",");
        if (length && strlen(suffix) == length && !strncasecmp(suffix, extensions, length))
            return 1;
        extensions += length;
        if (*extensions)
            extensions++;
    }
    return 0;
}
