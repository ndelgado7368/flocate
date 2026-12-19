#define _XOPEN_SOURCE 700
#include "editor.h"
#include "config.h"
#include "paths.h"
#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char *editor, *pdf_viewer;

static void set_command(const char *key, const char *value)
{
    if (!strcmp(key, "editor") && !editor)
        editor = strdup(value);
    if (!strcmp(key, "pdf_viewer") && !pdf_viewer)
        pdf_viewer = strdup(value);
}

void open_editor(const char *command, const char *path, long long line, int page)
{
    int pdf = accepts_path(path, "pdf");
    if (!command || !*command) {
        read_config(set_command, NULL);
        command = pdf ? pdf_viewer : editor;
    }
    if (pdf && !page)
        page = 1;
    if (pdf && (!command || !*command)) {
        fprintf(stderr, "flocate: set pdf_viewer in the config file or use --editor\n");
        exit(1);
    }
    if (!command || !*command)
        command = getenv("VISUAL");
    if (!command || !*command)
        command = getenv("EDITOR");
    if (!command || !*command) {
        fprintf(stderr, "flocate: choose an editor with --editor, the config file, VISUAL or EDITOR\n");
        exit(1);
    }

    char *copy = strdup(command);
    char **args = calloc(strlen(command) + 4, sizeof *args);
    if (!copy || !args)
        exit(1);
    int count = 0;
    int has_file = strstr(command, "{file}") != NULL;
    int has_line = strstr(command, "{line}") != NULL;
    if (*copy == '/' && access(copy, X_OK) == 0) {
        args[count++] = copy;
    } else {
        for (char *word = strtok(copy, " \t"); word; word = strtok(NULL, " \t"))
            args[count++] = expand_argument(word, path, line ? line : 1, page);
    }
    if (!count) {
        fprintf(stderr, "flocate: empty editor command\n");
        exit(1);
    }

    const char *name = strrchr(args[0], '/');
    name = name ? name + 1 : args[0];
    if (page || !line) {
        if (!has_file)
            args[count++] = (char *)path;
    } else if (!has_file && !has_line && (!strcmp(name, "code") || !strcmp(name, "code-insiders"))) {
        args[count++] = "--goto";
        args[count++] = expand_argument("{file}:{line}", path, line, page);
    } else if (!has_file) {
        if (!has_line)
            args[count++] = expand_argument("+{line}", path, line, page);
        args[count++] = (char *)path;
    }
    execvp(args[0], args);
    perror(args[0]);
    exit(1);
}
