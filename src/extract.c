#define _XOPEN_SOURCE 700
#include "extract.h"
#include "config.h"
#include "output.h"
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static char document_script[] = {
#include "document.inc"
    0
};

struct extractor {
    char *extension;
    char *command;
    char *program;
    int missing;
    int skipped;
    struct extractor *next;
};

static struct extractor *formats;

static int executable(const char *path)
{
    struct stat info;
    return !access(path, X_OK) && !stat(path, &info) && S_ISREG(info.st_mode);
}

static int available(const char *program)
{
    if (strchr(program, '/'))
        return executable(program);
    const char *path = getenv("PATH");
    if (!path)
        path = "/bin:/usr/bin";
    for (;;) {
        size_t length = strcspn(path, ":");
        size_t size = length + strlen(program) + 3;
        char *candidate = malloc(size);
        if (!candidate)
            exit(1);
        if (length)
            snprintf(candidate, size, "%.*s/%s", (int)length, path, program);
        else
            snprintf(candidate, size, "./%s", program);
        int found = executable(candidate);
        free(candidate);
        if (found)
            return 1;
        if (!path[length])
            break;
        path += length + 1;
    }
    return 0;
}

static struct extractor *lookup(const char *extension)
{
    for (struct extractor *item = formats; item; item = item->next)
        if (!strcasecmp(extension, item->extension))
            return item;
    return NULL;
}

static void add_format(const char *extension, const char *command)
{
    if (*extension == '.')
        extension++;
    struct extractor *item = lookup(extension);
    if (!item) {
        item = calloc(1, sizeof *item);
        if (!item)
            exit(1);
        item->extension = strdup(extension);
        item->next = formats;
        formats = item;
    }
    free(item->program);
    free(item->command);
    item->program = strndup(command, strcspn(command, " \t"));
    item->command = strdup(command);
    if (!item->command || !item->program)
        exit(1);
    item->missing = -1;
}

static int missing_program(struct extractor *item)
{
    if (item->missing == -1)
        item->missing = !available(item->program);
    return item->missing;
}

void load_extractors(void)
{
    const char *html = "lynx -stdin -dump -nolist -nonumbers -localhost -restrictions=all "
                       "-dont_wrap_pre -assume_charset=UTF-8 -display_charset=UTF-8";
    const char *python = "python3 -I -X utf8 -c {document_script} {file}";
    add_format("gz", "gzip -dc {file}");
    add_format("xz", "xz -dc {file}");
    add_format("bz2", "bzip2 -dc {file}");
    add_format("man", "man -l {file}");
    add_format("mbox", python);
    add_format("eml", python);
    add_format("xlsx", python);
    add_format("pptx", python);
    add_format("rtf", "unrtf --nopict --quiet --text {file}");
    add_format("doc", "antiword {file}");
    add_format("epub", "pandoc -f epub -t plain --wrap=none {file}");
    add_format("odt", "pandoc -f odt -t plain --wrap=none {file}");
    add_format("docx", "pandoc -f docx -t plain --wrap=none {file}");
    add_format("htm", html);
    add_format("html", html);
    add_format("pdf", "pdftotext -enc UTF-8 {file} -");
    read_config(NULL, add_format);
}

void show_formats(void)
{
    if (mode == HUMAN) {
        printf("%-15s %-20s %s\n", "FORMAT", "EXTRACTOR", "STATUS");
        printf("%-15s %-20s Available\n", "text", "built-in");
    } else {
        begin_record("format", NULL);
        string_field("format", "text");
        string_field("extractor", "built-in");
        string_field("status", "Available");
        end_record();
    }
    for (struct extractor *item = formats; item; item = item->next) {
        const char *label = !strcmp(item->extension, "man") ? "man, 1-9" : item->extension;
        const char *status = missing_program(item) ? "Missing" : "Available";
        if (mode == HUMAN)
            printf("%-15s %-20s %s\n", label, item->program, status);
        else {
            begin_record("format", NULL);
            string_field("format", label);
            string_field("extractor", item->program);
            string_field("status", status);
            end_record();
        }
    }
}

void report_missing(void)
{
    for (struct extractor *item = formats; item; item = item->next)
        if (item->skipped)
            fprintf(stderr, "Missing extractor: %s (.%s, %d skipped)\n",
                    item->program, item->extension, item->skipped);
}

struct extractor *extractor_for(const char *path)
{
    const char *dot = strrchr(path, '.');
    if (!dot || strchr(dot, '/'))
        return NULL;
    struct extractor *item = lookup(dot + 1);
    int compressed = !strcasecmp(dot, ".gz") || !strcasecmp(dot, ".bz2") || !strcasecmp(dot, ".xz");
    if (item && !compressed)
        return item;
    const char *end = compressed ? dot : path + strlen(path);
    const char *section = end;
    while (section > path && section[-1] != '.' && section[-1] != '/')
        section--;
    if (section > path && section[-1] == '.' && *section >= '1' && *section <= '9' &&
        (end == section + 1 || (end == section + 2 && section[1] == 'p')))
        return lookup("man");
    return item;
}

static void convert(const char *path, struct extractor *item)
{
    char *command = item->command;
    char **args = calloc(strlen(command) + 2, sizeof *args);
    if (!args)
        _exit(1);
    int input = open(strstr(command, "{file}") ? "/dev/null" : path, O_RDONLY);
    if (input < 0 || dup2(input, STDIN_FILENO) < 0) {
        perror(path);
        _exit(1);
    }
    if (input != STDIN_FILENO)
        close(input);
    int count = 0;
    for (char *word = strtok(command, " \t"); word; word = strtok(NULL, " \t")) {
        if (!strcmp(word, "{document_script}"))
            args[count++] = document_script;
        else
            args[count++] = expand_argument(word, path, 0, 0);
    }
    execvp(args[0], args);
    perror(item->program);
    _exit(1);
}

FILE *open_text(const char *path, struct extractor *item, int *missing)
{
    if (!item) {
        FILE *file = fopen(path, "rb");
        if (!file)
            perror(path);
        return file;
    }
    if (missing_program(item)) {
        *missing = 1;
        item->skipped++;
        fprintf(stderr, "flocate: skipping %s (missing %s)\n", path, item->program);
        return NULL;
    }
    FILE *text = tmpfile();
    if (!text) {
        perror("flocate: temporary text");
        return NULL;
    }
    pid_t child = fork();
    if (child == 0) {
        struct rlimit limit;
        if (getrlimit(RLIMIT_FSIZE, &limit)) {
            perror("flocate: output size limit");
            _exit(1);
        }
        if (limit.rlim_cur > 256 * 1024 * 1024)
            limit.rlim_cur = 256 * 1024 * 1024;
        if (setrlimit(RLIMIT_FSIZE, &limit) || dup2(fileno(text), STDOUT_FILENO) < 0) {
            perror("flocate: extractor output");
            _exit(1);
        }
        convert(path, item);
    }
    if (child < 0) {
        perror("flocate: fork");
        fclose(text);
        return NULL;
    }
    int status;
    while (waitpid(child, &status, 0) < 0) {
        if (errno == EINTR)
            continue;
        perror("flocate: waitpid");
        fclose(text);
        return NULL;
    }
    if (!WIFEXITED(status) || WEXITSTATUS(status) || fseek(text, 0, SEEK_SET)) {
        fprintf(stderr, "flocate: could not extract %s\n", path);
        fclose(text);
        return NULL;
    }
    return text;
}

int contains_pages(FILE *text)
{
    char buffer[8192];
    size_t length;
    int found = 0;
    while ((length = fread(buffer, 1, sizeof buffer, text))) {
        if (memchr(buffer, '\f', length)) {
            found = 1;
            break;
        }
    }
    if (ferror(text) || fseek(text, 0, SEEK_SET))
        return -1;
    return found;
}
