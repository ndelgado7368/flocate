#define _XOPEN_SOURCE 700
#include "config.h"
#include <errno.h>
#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

void read_config(setting_handler setting, setting_handler extractor)
{
    const char *base = getenv("XDG_CONFIG_HOME");
    const char *home = getenv("HOME");
    char *path;
    if (base && *base == '/')
        path = sqlite3_mprintf("%s/flocate/config", base);
    else if (home && *home)
        path = sqlite3_mprintf("%s/.config/flocate/config", home);
    else
        return;
    if (!path)
        exit(1);

    FILE *file = fopen(path, "r");
    if (!file && errno != ENOENT) {
        perror(path);
        exit(1);
    }
    sqlite3_free(path);
    if (!file)
        return;

    char *line = NULL;
    size_t size = 0;
    setting_handler handler = setting;
    while (getline(&line, &size, file) >= 0) {
        char *key = line + strspn(line, " \t");
        key[strcspn(key, "\r\n")] = 0;
        if (*key == '[') {
            handler = !strcmp(key, "[extractors]") ? extractor : setting;
            continue;
        }
        if (!handler || !*key || *key == '#' || *key == ';')
            continue;
        char *value = strchr(key, '=');
        if (!value)
            continue;
        *value++ = 0;
        key[strcspn(key, " \t")] = 0;
        value += strspn(value, " \t");
        size_t length = strlen(value);
        while (length && (value[length-1] == ' ' || value[length-1] == '\t'))
            value[--length] = 0;
        if (*key && *value)
            handler(key, value);
    }
    if (ferror(file)) {
        perror("flocate config");
        exit(1);
    }
    free(line);
    fclose(file);
}

char *expand_argument(const char *text, const char *path, long long line, int page)
{
    sqlite3_str *result = sqlite3_str_new(NULL);
    while (*text) {
        if (!strncmp(text, "{file}", 6)) {
            sqlite3_str_appendall(result, path);
            text += 6;
        } else if (!strncmp(text, "{page}", 6)) {
            sqlite3_str_appendf(result, "%d", page);
            text += 6;
        } else if (!strncmp(text, "{line}", 6)) {
            sqlite3_str_appendf(result, "%lld", line);
            text += 6;
        } else {
            sqlite3_str_appendchar(result, 1, *text++);
        }
    }
    char *argument = sqlite3_str_finish(result);
    if (!argument)
        exit(1);
    return argument;
}
