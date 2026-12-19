#define _XOPEN_SOURCE 700
#include "index.h"
#include "database.h"
#include "extract.h"
#include "output.h"
#include "paths.h"
#include <ctype.h>
#include <errno.h>
#include <ftw.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static const struct index_options *settings;
static const char *extensions;
static sqlite3_stmt *insert_page, *remove_pages, *get_info, *save_info;
static int updating, unchanged, removed_count, added;
static sqlite3_int64 last_id;

static void save_chunk(sqlite3_stmt *insert, int page, sqlite3_int64 first_line,
                       const char *text, int length)
{
    check(sqlite3_bind_int64(insert, 4, ++last_id));
    check(sqlite3_bind_int64(insert, 2, first_line));
    check(sqlite3_bind_text(insert, 3, text, length, SQLITE_TRANSIENT));
    execute(insert);
    if (page) {
        check(sqlite3_bind_int64(insert_page, 1, sqlite3_last_insert_rowid(database)));
        check(sqlite3_bind_int(insert_page, 2, page));
        execute(insert_page);
    }
}

static int read_chunks(FILE *file, sqlite3_stmt *insert, int extracted)
{
    char text[65536];
    int length = 0, saved = 0;
    int page = extracted ? contains_pages(file) : 0;
    if (page < 0)
        return -1;
    int has_text = 0;
    sqlite3_int64 line = 1, first_line = 1;
    int byte;

    while ((byte = fgetc(file)) != EOF) {
        if (byte == 0)
            return 0;

        if (page && byte == '\f') {
            if (length)
                save_chunk(insert, page, first_line, text, length);
            page++;
            line = first_line = 1;
            length = 0;
            continue;
        }
        if (length && length > settings->chunk_size - 4 && byte >= 0xc2 && byte <= 0xf4) {
            save_chunk(insert, page, first_line, text, length);
            saved = 1;
            first_line = line;
            length = 0;
        }
        if (!isspace(byte))
            has_text = 1;
        text[length++] = byte;
        if (byte == '\n')
            line++;

        int word_end = byte == ' ' || byte == '\t' || byte == '\n';
        int full = length == settings->chunk_size || line - first_line == settings->chunk_lines;
        int near_target = length >= settings->chunk_size / 2 && word_end;
        if (!full && !near_target)
            continue;

        save_chunk(insert, page, first_line, text, length);
        saved = 1;
        first_line = line;
        length = 0;
    }

    if (ferror(file))
        return -1;
    if (extracted && !has_text)
        return 0;
    if (length || (!extracted && !saved))
        save_chunk(insert, page, first_line, text, length);
    return 1;
}

static sqlite3_stmt *remove_old, *insert_chunk, *mark_seen;
static struct stat index_info;
static int indexed, skipped;

static void delete_previous(const char *path)
{
    check(sqlite3_bind_text(remove_pages, 1, path, -1, SQLITE_TRANSIENT));
    execute(remove_pages);
    check(sqlite3_bind_text(remove_old, 1, path, -1, SQLITE_TRANSIENT));
    execute(remove_old);
}

static int index_file(const char *path)
{
    struct extractor *extractor = extractor_for(path);
    int missing = 0;
    FILE *file = open_text(path, extractor, &missing);
    if (!file)
        return missing ? 0 : -1;

    run("SAVEPOINT current_file");
    delete_previous(path);
    check(sqlite3_bind_text(insert_chunk, 1, path, -1, SQLITE_TRANSIENT));
    int result = read_chunks(file, insert_chunk, extractor != NULL);
    if (result < 0)
        perror(path);
    fclose(file);

    if (result == 0 && extractor)
        fprintf(stderr, "flocate: no extractable text in %s\n", path);
    else if (result == 0)
        fprintf(stderr, "flocate: ignoring binary file %s\n", path);
    if (result <= 0)
        run("ROLLBACK TO current_file");
    run("RELEASE current_file");
    return result;
}

static int visit_file(const char *path, const struct stat *info, int type, struct FTW *entry)
{
    (void)entry;
    if (type == FTW_DNR || type == FTW_NS) {
        fprintf(stderr, "flocate: cannot read %s\n", path);
        return 1;
    }
    if (type != FTW_F || !S_ISREG(info->st_mode) || !accepts_path(path, extensions))
        return 0;

    if (info->st_dev == index_info.st_dev && info->st_ino == index_info.st_ino)
        return 0;
    const char *db_path = sqlite3_db_filename(database, "main");
    size_t length = strlen(db_path);
    if (!strncmp(db_path, path, length)) {
        const char *suffix = path + length;
        if (!*suffix || !strcmp(suffix, "-journal") || !strcmp(suffix, "-wal") ||
            !strcmp(suffix, "-shm"))
            return 0;
    }
    check(sqlite3_bind_text(mark_seen, 1, path, -1, SQLITE_TRANSIENT));
    execute(mark_seen);
    if (!sqlite3_changes(database))
        return 0;

    if (settings->max_file_size && info->st_size > settings->max_file_size) {
        skipped++;
        return 0;
    }
    check(sqlite3_bind_text(get_info, 1, path, -1, SQLITE_TRANSIENT));
    int existing = sqlite3_step(get_info);
    if (existing != SQLITE_ROW && existing != SQLITE_DONE)
        check(existing);
    int same = existing == SQLITE_ROW && info->st_size == sqlite3_column_int64(get_info, 0)
        && info->st_mtim.tv_sec == sqlite3_column_int64(get_info, 1)
        && info->st_mtim.tv_nsec == sqlite3_column_int64(get_info, 2);
    check(sqlite3_reset(get_info));
    if (updating && same) {
        unchanged++;
        return 0;
    }
    int result = index_file(path);
    if (result < 0)
        return 1;
    if (!result) {
        skipped++;
        return 0;
    }
    check(sqlite3_bind_text(save_info, 1, path, -1, SQLITE_TRANSIENT));
    check(sqlite3_bind_int64(save_info, 2, info->st_size));
    check(sqlite3_bind_int64(save_info, 3, info->st_mtim.tv_sec));
    check(sqlite3_bind_int64(save_info, 4, info->st_mtim.tv_nsec));
    execute(save_info);
    indexed++;
    added += existing == SQLITE_DONE;
    return 0;
}

static void remember_root(const char *path, int directory)
{
    sqlite3_stmt *root = prepare("INSERT OR IGNORE INTO roots VALUES(?,?,?)");
    check(sqlite3_bind_text(root, 1, path, -1, SQLITE_TRANSIENT));
    check(sqlite3_bind_text(root, 2, extensions ? extensions : "", -1, SQLITE_TRANSIENT));
    check(sqlite3_bind_int(root, 3, directory));
    execute(root);
    sqlite3_finalize(root);
}

static int scan_root(const char *path, int directory)
{
    struct stat info;
    if (lstat(path, &info) || (directory ? !S_ISDIR(info.st_mode) : !S_ISREG(info.st_mode))) {
        fprintf(stderr, "flocate: unavailable root %s, keeping previous entries\n", path);
        skipped++;
        return 0;
    }
    int result = nftw(path, visit_file, 16, FTW_PHYS);
    if (result < 0)
        perror(path);
    if (result || !directory)
        return result;
    sqlite3_stmt *scanned = prepare("INSERT OR IGNORE INTO scanned VALUES(?)");
    check(sqlite3_bind_text(scanned, 1, path, -1, SQLITE_TRANSIENT));
    execute(scanned);
    sqlite3_finalize(scanned);
    return 0;
}

static int update_roots(void)
{
    run("INSERT OR IGNORE INTO roots SELECT DISTINCT path,'',0 FROM previous "
        "WHERE path NOT IN (SELECT path FROM file_info)");
    sqlite3_stmt *roots = prepare("SELECT path, extensions, directory FROM roots ORDER BY path");
    int result;
    while ((result = sqlite3_step(roots)) == SQLITE_ROW) {
        const char *path = (const char *)sqlite3_column_text(roots, 0);
        const char *filter = (const char *)sqlite3_column_text(roots, 1);
        extensions = *filter ? filter : NULL;
        if (scan_root(path, sqlite3_column_int(roots, 2))) {
            sqlite3_finalize(roots);
            return 1;
        }
    }
    if (result != SQLITE_DONE)
        check(result);
    sqlite3_finalize(roots);
    extensions = NULL;
    return 0;
}

static void prune_missing(int all)
{
    sqlite3_stmt *paths = prepare(
        "SELECT DISTINCT path FROM previous p WHERE path NOT IN (SELECT path FROM seen) "
        "AND (? OR EXISTS (SELECT 1 FROM scanned s WHERE s.path='/' OR "
        "substr(p.path,1,length(s.path)+1)=s.path||'/'))");
    check(sqlite3_bind_int(paths, 1, all));
    sqlite3_stmt *forget = prepare("DELETE FROM file_info WHERE path=?");
    int result;
    while ((result = sqlite3_step(paths)) == SQLITE_ROW) {
        const char *path = (const char *)sqlite3_column_text(paths, 0);
        struct stat info;
        if (!lstat(path, &info) || (errno != ENOENT && errno != ENOTDIR))
            continue;
        delete_previous(path);
        check(sqlite3_bind_text(forget, 1, path, -1, SQLITE_TRANSIENT));
        execute(forget);
        removed_count++;
    }
    if (result != SQLITE_DONE)
        check(result);
    sqlite3_finalize(paths);
    sqlite3_finalize(forget);
}

static void create_pages(void)
{
    run("CREATE TABLE IF NOT EXISTS pdf_pages(chunk_id INTEGER PRIMARY KEY, page INTEGER)");
}

void create_index(void)
{
    run("CREATE VIRTUAL TABLE IF NOT EXISTS chunks USING fts5("
        "path UNINDEXED, first_line UNINDEXED, body)");
    create_pages();
    run("CREATE TABLE IF NOT EXISTS roots(path TEXT, extensions TEXT, directory INTEGER,"
        "PRIMARY KEY(path, extensions));"
        "CREATE TABLE IF NOT EXISTS file_info(path TEXT PRIMARY KEY, size INTEGER, "
        "mtime INTEGER, nsec INTEGER);"
        "CREATE TABLE IF NOT EXISTS chunk_sequence(last_id INTEGER);"
        "INSERT INTO chunk_sequence SELECT coalesce(max(rowid),0) FROM chunks "
        "HAVING NOT EXISTS(SELECT 1 FROM chunk_sequence)");
}

int build_index(char **files, int reset, int prune, const struct index_options *options)
{
    settings = options;
    updating = settings->updating;
    extensions = settings->extensions;
    const char *path = sqlite3_db_filename(database, "main");
    if (stat(path, &index_info)) {
        perror(path);
        return 1;
    }
    run("BEGIN IMMEDIATE");
    create_index();
    sqlite3_stmt *sequence = prepare("SELECT last_id FROM chunk_sequence");
    int step = sqlite3_step(sequence);
    if (step != SQLITE_ROW)
        check(step);
    last_id = sqlite3_column_int64(sequence, 0);
    sqlite3_finalize(sequence);
    if (reset) {
        fprintf(stderr, "Rebuilding %s\n", sqlite3_db_filename(database, "main"));
        run("DELETE FROM roots; DELETE FROM file_info; DELETE FROM pdf_pages; DELETE FROM chunks");
    }

    run("CREATE TEMP TABLE scanned(path TEXT PRIMARY KEY)");
    get_info = prepare("SELECT size,mtime,nsec FROM file_info WHERE path=?");
    save_info = prepare("INSERT OR REPLACE INTO file_info VALUES(?,?,?,?)");
    run("CREATE TEMP TABLE seen(path TEXT PRIMARY KEY)");
    run("CREATE TEMP TABLE previous AS SELECT rowid AS id, path FROM chunks");
    run("CREATE INDEX temp.by_path ON previous(path)");
    mark_seen = prepare("INSERT OR IGNORE INTO seen VALUES(?)");
    remove_old = prepare("DELETE FROM chunks WHERE rowid IN "
                         "(SELECT id FROM previous WHERE path = ?)");
    remove_pages = prepare("DELETE FROM pdf_pages WHERE chunk_id IN "
                           "(SELECT id FROM previous WHERE path = ?)");
    insert_page = prepare("INSERT INTO pdf_pages VALUES(?, ?)");
    insert_chunk = prepare("INSERT INTO chunks(path,first_line,body,rowid) VALUES(?,?,?,?)");
    int directories = 0;
    int failed = updating ? update_roots() : 0;
    if (!failed && (updating || prune))
        prune_missing(prune);
    for (; *files; files++) {
        char *path = realpath(*files, NULL);
        int result = path ? nftw(path, visit_file, 16, FTW_PHYS) : -1;
        if (result < 0)
            perror(*files);
        struct stat info;
        if (!result && !stat(path, &info)) {
            int directory = S_ISDIR(info.st_mode);
            remember_root(path, directory);
            directories += directory;
        }
        free(path);
        if (result) {
            failed = 1;
            break;
        }
    }
    sequence = prepare("UPDATE chunk_sequence SET last_id=?");
    check(sqlite3_bind_int64(sequence, 1, last_id));
    execute(sequence);
    sqlite3_finalize(sequence);
    sqlite3_finalize(get_info);
    sqlite3_finalize(save_info);
    sqlite3_finalize(mark_seen);
    sqlite3_finalize(remove_old);
    sqlite3_finalize(insert_chunk);
    sqlite3_finalize(insert_page);
    sqlite3_finalize(remove_pages);
    int empty_scan = directories && !skipped && !reset;
    int rollback = failed || (!indexed && !updating && !prune && !empty_scan);
    run(rollback ? "ROLLBACK" : "COMMIT");
    if (rollback) {
        output_error(failed ? "indexing failed, transaction rolled back" : "no accepted files");
        fprintf(stderr, "flocate: index unchanged\n");
    }
    fprintf(stderr, "Indexed: %d  Skipped: %d  Failed: %d\n",
            rollback ? 0 : indexed, skipped, failed);
    if (updating || prune)
        fprintf(stderr, "Unchanged: %d  Added: %d  Modified: %d  Removed: %d\n",
                unchanged, added, indexed - added, removed_count);
    if (mode != HUMAN) {
        begin_record(prune ? "prune" : updating ? "update" : "index", db_name());
        integer_field("indexed", rollback ? 0 : indexed);
        integer_field("added", rollback ? 0 : added);
        integer_field("modified", rollback ? 0 : indexed - added);
        integer_field("unchanged", unchanged);
        integer_field("removed", rollback ? 0 : removed_count);
        integer_field("skipped", skipped);
        integer_field("failed", failed);
        end_record();
    }
    report_missing();
    return rollback;
}

int remove_files(char **files)
{
    run("BEGIN IMMEDIATE");
    create_index();
    sqlite3_stmt *forget = prepare("DELETE FROM file_info WHERE path=?");
    sqlite3_stmt *unregister = prepare("DELETE FROM roots WHERE path=? AND directory=0");
    sqlite3_stmt *pages = prepare("DELETE FROM pdf_pages WHERE chunk_id IN "
                                  "(SELECT rowid FROM chunks WHERE path = ?)");
    sqlite3_stmt *remove = prepare("DELETE FROM chunks WHERE path = ?");
    int removed = 0;
    for (; *files; files++) {
        char *path = realpath(*files, NULL);
        char *absolute = NULL;
        if (!path && **files != '/') {
            char *directory = realpath(".", NULL);
            if (!directory) {
                perror(".");
                exit(1);
            }
            absolute = sqlite3_mprintf("%s/%s", directory, *files);
            free(directory);
        }
        const char *target = path ? path : absolute ? absolute : *files;
        check(sqlite3_bind_text(pages, 1, target, -1, SQLITE_TRANSIENT));
        execute(pages);
        check(sqlite3_bind_text(remove, 1, target, -1, SQLITE_TRANSIENT));
        execute(remove);
        if (sqlite3_changes(database))
            removed++;
        else
            fprintf(stderr, "flocate: not indexed: %s\n", target);
        check(sqlite3_bind_text(forget, 1, target, -1, SQLITE_TRANSIENT));
        execute(forget);
        check(sqlite3_bind_text(unregister, 1, target, -1, SQLITE_TRANSIENT));
        execute(unregister);
        free(path);
        sqlite3_free(absolute);
    }
    sqlite3_finalize(forget);
    sqlite3_finalize(unregister);
    sqlite3_finalize(remove);
    sqlite3_finalize(pages);
    run("COMMIT");
    if (mode != HUMAN) {
        begin_record("remove", db_name());
        integer_field("removed", removed);
        end_record();
    }
    return removed ? 0 : 1;
}
