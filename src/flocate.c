#define _XOPEN_SOURCE 700
#include "browser.h"
#include "config.h"
#include "database.h"
#include "extract.h"
#include "index.h"
#include "output.h"
#include "paths.h"
#include "search.h"
#include <ctype.h>
#include <errno.h>
#include <getopt.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static struct index_options index_options = { .chunk_size = 8192, .chunk_lines = 40 };
static const char *default_db;

static int usage(FILE *output)
{
    fputs("Usage: flocate [-g | -d DB] [options] QUERY\n"
          "       flocate [-g | -d DB] -i[r] [-e EXT,...] FILE_OR_DIR...\n"
          "       flocate -u | --init | --list | --status | --files | --remove FILE...\n"
          "       flocate --prune | --check | --optimize | --formats | --version\n"
          "  -g / -d DB   Personal / named or explicit database (repeat -d for search)\n"
          "  -i / -ir     Add or refresh recursively / rebuild\n"
          "  -u           Refresh remembered files and directories\n"
          "  -f GLOB      Find indexed filenames\n"
          "  --group      Best match and matching chunk count per file\n"
          "  -e c,h       Filter by extension\n"
          "  --path TEXT  Include paths containing TEXT, --exclude TEXT omits them\n"
          "  --modified 7d  Modified within interval (s,m,h,d,w)\n"
          "  --size +1M   Size in bytes or K,M,G with optional + or -\n"
          "  -p           Plain output without pager\n"
          "  -n COUNT     Results per database (default 20, 0 for all)\n"
          "  --offset N   Skip N results per database\n"
          "  -C LINES     Surrounding lines\n"
          "  --json | --jsonl | --csv   Machine-readable output\n"
          "  --chunk ID   Retrieve indexed text from a single database\n"
          "  --open N     Open result N in the editor or PDF viewer\n"
          "  --editor CMD Override command ({file}, {line}, {page})\n"
          "  No query     Live terminal search\n", output);
    return output == stdout ? 0 : 2;
}

static void invalid(const char *text)
{
    output_error("invalid option or value");
    finish_output(2);
    fprintf(stderr, "flocate: invalid option or value: %s\n", text);
    exit(2);
}

static long long quantity(const char *text, int duration)
{
    errno = 0;
    char *end;
    long long value = strtoll(text, &end, 10);
    if (errno || !isdigit((unsigned char)*text) || (*end && end[1]))
        invalid(text);
    long long scale = 1;
    if (duration) {
        switch (*end) {
        case 's': break;
        case 'm': scale = 60; break;
        case 'h': scale = 3600; break;
        case 'd': scale = 86400; break;
        case 'w': scale = 604800; break;
        default: invalid(text);
        }
    } else {
        switch (toupper((unsigned char)*end)) {
        case 0: case 'B': break;
        case 'K': scale = 1024; break;
        case 'M': scale = 1024 * 1024; break;
        case 'G': scale = 1024 * 1024 * 1024; break;
        default: invalid(text);
        }
    }
    if (value > LLONG_MAX / scale)
        invalid(text);
    return value * scale;
}

static int number(const char *text)
{
    long long value = quantity(text, 0);
    if (value > INT_MAX || !isdigit((unsigned char)text[strlen(text)-1]))
        invalid(text);
    return (int)value;
}

static void setting(const char *key, const char *value)
{
    if (!strcmp(key, "max_results"))
        search_options.limit = number(value);
    else if (!strcmp(key, "context"))
        search_options.context = number(value);
    else if (!strcmp(key, "default_database"))
        default_db = strdup(value);
    else if (!strcmp(key, "chunk_lines")) {
        index_options.chunk_lines = number(value);
        if (!index_options.chunk_lines)
            invalid(value);
    } else if (!strcmp(key, "chunk_size")) {
        long long size = quantity(value, 0);
        if (size < 4 || size > 65536)
            invalid(value);
        index_options.chunk_size = (int)size;
    } else if (!strcmp(key, "max_file_size"))
        index_options.max_file_size = quantity(value, 0);
}

enum { SEARCH, INDEX, INIT = 256, LIST, STATUS, FILES, REMOVE, OPEN, EDITOR, FORMATS,
       UPDATE, PRUNE, CHECK, OPTIMIZE, VERSION, GROUP, PATH, EXCLUDE, MODIFIED,
       SIZE, CHUNK, OFFSET, ARG_JSON, ARG_JSONL, ARG_CSV };

static const struct option options[] = {
    {"init", no_argument, NULL, INIT},
    {"formats", no_argument, NULL, FORMATS},
    {"list", no_argument, NULL, LIST},
    {"status", no_argument, NULL, STATUS},
    {"files", no_argument, NULL, FILES},
    {"remove", no_argument, NULL, REMOVE},
    {"update", no_argument, NULL, 'u'},
    {"prune", no_argument, NULL, PRUNE},
    {"check", no_argument, NULL, CHECK},
    {"optimize", no_argument, NULL, OPTIMIZE},
    {"group", no_argument, NULL, GROUP},
    {"path", required_argument, NULL, PATH},
    {"exclude", required_argument, NULL, EXCLUDE},
    {"modified", required_argument, NULL, MODIFIED},
    {"size", required_argument, NULL, SIZE},
    {"offset", required_argument, NULL, OFFSET},
    {"chunk", required_argument, NULL, CHUNK},
    {"json", no_argument, NULL, ARG_JSON},
    {"jsonl", no_argument, NULL, ARG_JSONL},
    {"csv", no_argument, NULL, ARG_CSV},
    {"open", required_argument, NULL, OPEN},
    {"editor", required_argument, NULL, EDITOR},
    {"version", no_argument, NULL, VERSION},
    {"help", no_argument, NULL, 'h'},
    {NULL, 0, NULL, 0}
};

static int arguments_error(void)
{
    if (mode != HUMAN) {
        output_error("invalid arguments");
        finish_output(2);
    }
    return usage(stderr);
}

int main(int argc, char **argv)
{
    int plain = 0, reset = 0, global = 0, action = SEARCH;
    const char *selections[argc], *pattern = NULL;
    int selected = 0, explicit_limit = 0, formats = 0;
    int option;
    for (int i = 1; i < argc && strcmp(argv[i], "--"); i++) {
        if (!strcmp(argv[i], "--json")) mode = JSON;
        if (!strcmp(argv[i], "--jsonl")) mode = JSONL;
    }
    read_config(setting, NULL);
    while ((option = getopt_long(argc, argv, "iruhpn:gd:e:C:f:", options, NULL)) != -1) {
        switch (option) {
        case 'i': case 'u': case 'f': case INIT: case FORMATS: case LIST: case STATUS:
        case FILES: case REMOVE: case CHECK: case PRUNE: case OPTIMIZE:
            if (action != SEARCH)
                return arguments_error();
            action = option;
            if (option == 'i') action = INDEX;
            if (option == 'u') action = UPDATE;
            if (option == 'f') {
                action = FILES;
                pattern = optarg;
            }
            break;
        case 'r': reset = 1; break;
        case 'p': plain = 1; break;
        case 'g': global = 1; break;
        case 'd':
            if (!*optarg)
                return arguments_error();
            selections[selected++] = optarg;
            break;
        case 'e': search_options.extensions = optarg; break;
        case 'n': search_options.limit = number(optarg); explicit_limit = 1; break;
        case 'C': search_options.context = number(optarg); break;
        case OFFSET: search_options.offset = number(optarg); break;
        case CHUNK:
            search_options.chunk_id = quantity(optarg, 0);
            if (!search_options.chunk_id || !isdigit((unsigned char)optarg[strlen(optarg)-1]))
                invalid(optarg);
            break;
        case GROUP: search_options.grouped = 1; break;
        case PATH: search_options.path_filter = optarg; break;
        case EXCLUDE: search_options.excluded = optarg; break;
        case MODIFIED: search_options.modified_since = time(NULL) - quantity(optarg, 1); break;
        case SIZE:
            search_options.size_filter = optarg;
            search_options.size_bytes = quantity(optarg + (*optarg == '+' || *optarg == '-'), 0);
            break;
        case ARG_JSON: mode = JSON; formats++; break;
        case ARG_JSONL: mode = JSONL; formats++; break;
        case ARG_CSV: mode = CSV; formats++; break;
        case OPEN:
            search_options.open_rank = number(optarg);
            if (!search_options.open_rank)
                invalid(optarg);
            break;
        case EDITOR: search_options.editor = optarg; break;
        case VERSION:
            if (mode == HUMAN)
                puts("flocate " FLOCATE_VERSION);
            else {
                begin_output(NULL, 0);
                begin_record("version", NULL);
                string_field("version", FLOCATE_VERSION);
                end_record();
                finish_output(0);
            }
            return 0;
        case 'h':
            if (mode == HUMAN)
                return usage(stdout);
            if (mode == CSV)
                return arguments_error();
            char *help = NULL;
            size_t length = 0;
            FILE *stream = open_memstream(&help, &length);
            if (!stream)
                return arguments_error();
            usage(stream);
            fclose(stream);
            begin_output(NULL, 0);
            begin_record("help", NULL);
            string_field("text", help);
            end_record();
            finish_output(0);
            free(help);
            return 0;
        default: return arguments_error();
        }
    }

    int arguments = argc - optind;
    const char *query = arguments ? argv[optind] : pattern;
    search_options.live = action == SEARCH && !arguments && !search_options.chunk_id;
    const char *term = getenv("TERM");
    int opening = search_options.editor || search_options.open_rank;
    int reading_chunk = search_options.chunk_id != 0;
    int interactive = action == SEARCH && !reading_chunk && !search_options.open_rank &&
                      !plain && mode == HUMAN && isatty(STDIN_FILENO) &&
                      isatty(STDOUT_FILENO) && term && strcmp(term, "dumb");
    int filtered = search_options.modified_since || search_options.path_filter ||
                   search_options.excluded || search_options.size_filter;
    if (action == FILES && !explicit_limit)
        search_options.limit = 0;
    begin_output(action == SEARCH || action == FILES ? query : NULL, search_options.offset);

    if ((global && selected) || (reset && action != INDEX) || formats > 1)
        return arguments_error();
    if (selected > 1 && (action != SEARCH || search_options.open_rank ||
                         reading_chunk || search_options.live))
        return arguments_error();
    if ((action == INIT || action == LIST || action == FORMATS) && (selected || global))
        return arguments_error();
    if (action != SEARCH && (opening || search_options.grouped || reading_chunk))
        return arguments_error();
    if ((mode != HUMAN && opening) || (mode == CSV && (action != SEARCH || reading_chunk)))
        return arguments_error();
    if (reading_chunk && (arguments || search_options.offset ||
                          search_options.grouped || search_options.open_rank))
        return arguments_error();
    if (search_options.live && !interactive)
        return arguments_error();
    if (action != FILES && action != SEARCH &&
        (filtered || (search_options.extensions && action != INDEX)))
        return arguments_error();
    if (action == SEARCH && arguments > 1)
        return arguments_error();
    if (action == INDEX || action == REMOVE) {
        if (!arguments)
            return arguments_error();
    } else if (action != SEARCH && arguments)
        return arguments_error();

    index_options.updating = action == UPDATE;
    int create = action == INDEX || action == INIT;
    int write = create || index_options.updating || action == REMOVE ||
                action == PRUNE || action == CHECK || action == OPTIMIZE;
    if (write)
        umask(0077);
    if (action == FORMATS || action == INDEX || action == SEARCH || index_options.updating)
        load_extractors();
    if (action == FORMATS || action == LIST) {
        int status = 0;
        if (action == FORMATS)
            show_formats();
        else
            status = list_databases();
        finish_output(status);
        return status;
    }
    if (!selected)
        selections[selected++] = action == INIT ? "./.flocate.db" : NULL;

    FILE *page = interactive ? tmpfile() : NULL;
    FILE *output = page ? page : stdout;
    int status = 0;
    for (int i = 0; i < selected; i++) {
        char *path = database_path(selections[i], global, create, default_db);
        open_database(path, write, create);
        if (selected == 1)
            output_database(db_name());
        free(path);
        if (selected > 1 && mode == HUMAN) {
            fputs("Database: ", output);
            print_path(output, db_name());
            fputc('\n', output);
        }
        switch (action) {
        case INDEX: case UPDATE: case PRUNE:
            index_options.extensions = search_options.extensions;
            status = build_index(argv + optind, reset, action == PRUNE, &index_options);
            break;
        case INIT: create_index(); show_status(); break;
        case STATUS: show_status(); break;
        case FILES: show_files(pattern); break;
        case REMOVE: status = remove_files(argv + optind); break;
        case CHECK: case OPTIMIZE: maintain_database(action == CHECK); break;
        default:
            if (!search_options.live)
                status = search(output, query);
            if ((search_options.live || search_options.grouped) && selected == 1 && page &&
                browse_results(page, search_options.editor, search_options.context,
                               reload_search, query, search_options.grouped)) {
                fclose(page);
                page = NULL;
            } else if (search_options.live) {
                fprintf(stderr, "Live search requires ncurses.\n");
                return 2;
            }
        }
        check(sqlite3_close(database));
    }
    if (page) {
        if (browse_results(page, search_options.editor, search_options.context, NULL, query, 0))
            fclose(page);
        else
            browse(page);
    }
    finish_output(status);
    return status;
}
