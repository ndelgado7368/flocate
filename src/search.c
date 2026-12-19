#define _XOPEN_SOURCE 700
#include "search.h"
#include "browser.h"
#include "database.h"
#include "editor.h"
#include "extract.h"
#include "output.h"
#include "paths.h"
#include <fnmatch.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

struct search_options search_options = { .limit = 20, .context = -1 };
static const char *exact_path;

static int filter_path(const char *path)
{
    if (exact_path && strcmp(path, exact_path))
        return 0;
    if (!accepts_path(path, search_options.extensions))
        return 0;
    if (search_options.path_filter && !strstr(path, search_options.path_filter))
        return 0;
    if (search_options.excluded && strstr(path, search_options.excluded))
        return 0;
    if (!search_options.size_filter && !search_options.modified_since)
        return 1;
    struct stat info;
    if (stat(path, &info) || info.st_mtime < search_options.modified_since)
        return 0;
    if (!search_options.size_filter)
        return 1;
    if (*search_options.size_filter == '+')
        return info.st_size > search_options.size_bytes;
    if (*search_options.size_filter == '-')
        return info.st_size < search_options.size_bytes;
    return info.st_size == search_options.size_bytes;
}

void show_files(const char *pattern)
{
    sqlite3_stmt *files = prepare("SELECT DISTINCT path FROM chunks ORDER BY path");
    int result, count = 0;
    while ((result = sqlite3_step(files)) == SQLITE_ROW) {
        const char *path = (const char *)sqlite3_column_text(files, 0);
        const char *name = strrchr(path, '/');
        name = name ? name + 1 : path;
        if (pattern && fnmatch(pattern, name, 0))
            continue;
        if (!filter_path(path) || count++ < search_options.offset)
            continue;
        if (search_options.limit && count - search_options.offset > search_options.limit) {
            truncated = 1;
            break;
        }
        if (mode == HUMAN)
            puts(path);
        else {
            begin_record("file", db_name());
            string_field("path", path);
            end_record();
        }
    }
    if (result != SQLITE_DONE && result != SQLITE_ROW)
        check(result);
    check(sqlite3_finalize(files));
}

static void print_text(FILE *output, const unsigned char *text, int styled)
{
    int space = 1;
    for (; *text; text++) {
        if (*text == 1 || *text == 2) {
            if (styled)
                fputs(*text == 1 ? "\033[1;33m" : "\033[0m", output);
            else
                fputc(*text == 1 ? '[' : ']', output);
            space = 0;
            continue;
        }
        if (*text <= ' ' || *text == 127) {
            if (!space)
                fputc(' ', output);
            space = 1;
            continue;
        }
        fputc(*text, output);
        space = 0;
    }
}

void print_path(FILE *output, const char *path)
{
    for (; *path; path++) {
        unsigned char byte = *path;
        fputc(byte < 32 || byte == 127 ? '?' : byte, output);
    }
}

void browse(FILE *page)
{
    if (fflush(page) || ferror(page) || fseek(page, 0, SEEK_SET)) {
        fprintf(stderr, "flocate: cannot prepare results. Try -p.\n");
        exit(1);
    }
    if (dup2(fileno(page), STDIN_FILENO) < 0) {
        perror("flocate");
        exit(1);
    }
    fclose(page);
    setenv("LESSSECURE", "1", 1);
    unsetenv("LESS");
    execlp("less", "less", "-R", "-i", "-Psflocate  |  arrows scroll  space/b page  / find  q quit", (char *)NULL);
    char buffer[4096];
    while (fgets(buffer, sizeof buffer, stdin))
        fputs(buffer, stdout);
}



static sqlite3_int64 match_line(const char *body, sqlite3_int64 first)
{
    for (; *body && *body != 1; body++)
        first += *body == '\n';
    return first;
}

static void print_context(FILE *output, sqlite3_stmt *match, sqlite3_int64 line)
{
    sqlite3_int64 id = sqlite3_column_int64(match, 4);
    sqlite3_int64 last = line;
    if (search_options.chunk_id) {
        const char *body = (const char *)sqlite3_column_text(match, 3);
        for (; *body; body++)
            last += *body == '\n' && body[1];
    }
    sqlite3_stmt *nearby = prepare(
        "SELECT chunks.rowid, first_line, body FROM chunks "
        "LEFT JOIN pdf_pages ON chunk_id = chunks.rowid "
        "WHERE chunks.rowid BETWEEN ? AND ? AND path = ? AND page IS ? ORDER BY chunks.rowid");
    check(sqlite3_bind_int64(nearby, 1, id - search_options.context - 1));
    check(sqlite3_bind_int64(nearby, 2, id + search_options.context + 1));
    check(sqlite3_bind_value(nearby, 3, sqlite3_column_value(match, 0)));
    check(sqlite3_bind_value(nearby, 4, sqlite3_column_value(match, 5)));
    int result;
    int start = 1;
    while ((result = sqlite3_step(nearby)) == SQLITE_ROW) {
        sqlite3_int64 number = sqlite3_column_int64(nearby, 1);
        const char *body = (const char *)sqlite3_column_text(nearby, 2);
        if (sqlite3_column_int64(nearby, 0) == id)
            body = (const char *)sqlite3_column_text(match, 3);
        while (*body && number <= last + search_options.context) {
            size_t length = strcspn(body, "\n");
            if (number >= line - search_options.context) {
                if (start && mode == HUMAN)
                    fprintf(output, "  %c %5lld  ", number == line ? '>' : ' ', number);
                for (size_t i = 0; i < length; i++) {
                    unsigned char byte = body[i];
                    if (mode != HUMAN) {
                        if (search_options.chunk_id || (byte != 1 && byte != 2))
                            fputc(byte, output);
                        continue;
                    }
                    if (byte == 1 || byte == 2)
                        byte = byte == 1 ? '[' : ']';
                    fputc((byte < 32 && byte != '\t') || byte == 127 ? ' ' : byte, output);
                }
                start = body[length] == '\n';
                if (start)
                    fputc('\n', output);
            }
            body += length;
            if (*body) {
                number++;
                body++;
            }
        }
    }
    if (!start)
        fputc('\n', output);
    if (result != SQLITE_DONE)
        check(result);
    check(sqlite3_finalize(nearby));
}

static sqlite3_stmt *search_statement(const char *query)
{
    if (search_options.chunk_id) {
        sqlite3_stmt *item = prepare(
            "SELECT path, first_line, body, body, chunks.rowid, page, NULL, body, 1 "
            "FROM chunks LEFT JOIN pdf_pages ON chunk_id = chunks.rowid WHERE chunks.rowid=?");
        check(sqlite3_bind_int64(item, 1, search_options.chunk_id));
        return item;
    }

    const char *hits =
        "SELECT path, first_line, snippet(chunks,2,char(1),char(2),'...',20) AS excerpt,"
        "highlight(chunks,2,char(1),char(2)) AS marked, chunks.rowid AS id, page,"
        "rank AS score, snippet(chunks,2,'','','...',20) AS plain "
        "FROM chunks LEFT JOIN pdf_pages ON chunk_id = chunks.rowid WHERE chunks MATCH ?";
    const char *order = search_options.grouped ?
        "WITH hits AS MATERIALIZED (%s), ranked AS (SELECT *, count(*) OVER(PARTITION BY path) AS total,"
        "row_number() OVER(PARTITION BY path ORDER BY score,id) AS pos FROM hits) "
        "SELECT * FROM ranked WHERE pos=1 ORDER BY score,id" :
        "%s ORDER BY score,id";
    char *sql = sqlite3_mprintf(order, hits);
    sqlite3_stmt *matches = prepare(sql);
    sqlite3_free(sql);
    check(sqlite3_bind_text(matches, 1, query, -1, SQLITE_STATIC));
    return matches;
}

static void export_match(sqlite3_stmt *match, const char *path, sqlite3_int64 line, int page)
{
    char *nearby = NULL;
    if (search_options.context >= 0) {
        size_t length = 0;
        FILE *stream = open_memstream(&nearby, &length);
        if (!stream)
            exit(1);
        print_context(stream, match, line);
        if (fclose(stream))
            exit(1);
    }
    begin_record(search_options.chunk_id ? "chunk" : search_options.grouped ? "group" : "match", db_name());
    string_field("path", path);
    integer_field("chunk_id", sqlite3_column_int64(match, 4));
    integer_field("line", line);
    if (page)
        integer_field("page", page);
    else
        string_field("page", NULL);
    if (search_options.chunk_id)
        string_field("score", NULL);
    else
        score_field(sqlite3_column_double(match, 6));
    string_field(search_options.chunk_id ? "text" : "snippet", (const char *)sqlite3_column_text(match, 7));
    if (search_options.grouped)
        integer_field("matching_chunks", sqlite3_column_int64(match, 8));
    else
        string_field("matching_chunks", NULL);
    string_field("context", nearby);
    if (mode != CSV) {
        integer_field("first_line", sqlite3_column_int64(match, 1));
        string_field("location", page ? "page" : extractor_for(path) ? "extracted_line" : "line");
    }
    end_record();
    free(nearby);
}

static void display_match(FILE *output, sqlite3_stmt *match, int rank)
{
    const char *path = (const char *)sqlite3_column_text(match, 0);
    int page = sqlite3_column_int(match, 5);
    sqlite3_int64 first = sqlite3_column_int64(match, 1);
    sqlite3_int64 line = match_line((const char *)sqlite3_column_text(match, 3), first);
    if (search_options.chunk_id)
        line = first;
    if (mode != HUMAN) {
        export_match(match, path, line, page);
        return;
    }
    if (search_options.chunk_id) {
        if (search_options.context >= 0)
            print_context(output, match, line);
        else
            fputs((const char *)sqlite3_column_text(match, 2), output);
        return;
    }
    int extracted = extractor_for(path) != NULL;
    const char *label = accepts_path(path, "html,htm") ? "rendered line" : "extracted line";
    if (search_options.open_rank) {
        if (access(path, R_OK)) {
            perror(path);
            exit(1);
        }
        open_editor(search_options.editor, path, extracted ? 0 : line, page);
    }

    int styled = output != stdout;
    if (styled) {
        const char *name = strrchr(path, '/');
        fprintf(output, "\033[1;36m%2d  ", rank);
        print_path(output, name ? name + 1 : path);
        char location[64];
        if (page)
            snprintf(location, sizeof location, "page %d", page);
        else
            snprintf(location, sizeof location, "%s %lld", extracted ? label : "line", line);
        if (search_options.grouped) {
            size_t used = strlen(location);
            snprintf(location + used, sizeof location - used, " (%lld chunks)", sqlite3_column_int64(match, 8));
        }
        fprintf(output, "\033[0m  %s\n", location);
        add_result(output, sqlite3_db_filename(database, "main"), path,
                   extracted ? 0 : line, page, location,
                   (const char *)sqlite3_column_text(match, 2));
    } else {
        print_path(output, path);
        if (search_options.grouped)
            fprintf(output, " (%lld matching chunks)", sqlite3_column_int64(match, 8));
        if (page)
            fprintf(output, ":page %d:", page);
        else if (extracted)
            fprintf(output, ":%s %lld:", label, line);
        else
            fprintf(output, ":%lld:", line);
    }
    if (search_options.context >= 0) {
        if (!styled)
            fputc('\n', output);
        print_context(output, match, line);
    } else {
        fputs(styled ? "    " : " ", output);
        print_text(output, sqlite3_column_text(match, 2), styled);
        fputc('\n', output);
    }
    if (styled)
        fputs("\033[0m\n", output);
}

int search(FILE *output, const char *query)
{
    if (sqlite3_table_column_metadata(database, "main", "pdf_pages", "page",
                                      NULL, NULL, NULL, NULL, NULL) != SQLITE_OK)
        run("CREATE TEMP TABLE IF NOT EXISTS pdf_pages(chunk_id INTEGER PRIMARY KEY, page INTEGER)");
    sqlite3_stmt *matches = search_statement(query);
    int count = 0, skip = search_options.offset;
    int result;
    while ((result = sqlite3_step(matches)) == SQLITE_ROW) {
        if (!filter_path((const char *)sqlite3_column_text(matches, 0)))
            continue;
        if (skip) {
            skip--;
            continue;
        }
        count++;
        if (search_options.open_rank && count != search_options.open_rank)
            continue;
        if (!search_options.open_rank && search_options.limit && count > search_options.limit) {
            truncated = 1;
            if (output != stdout)
                fprintf(output, "Showing the best %d matches. Use -n 0 for all.\n", search_options.limit);
            break;
        }
        display_match(output, matches, count);
    }
    if (result != SQLITE_DONE && result != SQLITE_ROW)
        check(result);
    check(sqlite3_finalize(matches));
    if (search_options.chunk_id && !count) {
        output_error("chunk not found");
        fprintf(stderr, "flocate: chunk not found\n");
        return 1;
    }
    if (!count && output != stdout)
        fputs("No matches.\n", output);
    if (search_options.open_rank) {
        fprintf(stderr, "flocate: no result at rank %d\n", search_options.open_rank);
        return 1;
    }
    return 0;
}

void reload_search(FILE *output, const char *query, const char *path)
{
    int original_group = search_options.grouped, original_offset = search_options.offset;
    exact_path = path;
    if (path)
        search_options.grouped = search_options.offset = 0;
    if (search_options.live) {
        sqlite3_str *terms = sqlite3_str_new(database);
        char *input = strdup(query);
        if (!input)
            exit(1);
        for (char *word = strtok(input, " \t"); word; word = strtok(NULL, " \t"))
            sqlite3_str_appendf(terms, "\"%w\"* ", word);
        char *expression = sqlite3_str_finish(terms);
        if (expression)
            search(output, expression);
        sqlite3_free(expression);
        free(input);
    } else
        search(output, query);
    search_options.grouped = original_group;
    search_options.offset = original_offset;
    exact_path = NULL;
}
