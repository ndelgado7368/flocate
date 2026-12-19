#include "database.h"
#include "output.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

sqlite3 *database;

const char *db_name(void)
{
    return sqlite3_db_filename(database, "main");
}

void check(int result)
{
    if (result == SQLITE_OK)
        return;

    output_error(sqlite3_errmsg(database));
    fprintf(stderr, "flocate: %s\n", sqlite3_errmsg(database));
    exit(1);
}

void run(const char *sql)
{
    check(sqlite3_exec(database, sql, NULL, NULL, NULL));
}

sqlite3_stmt *prepare(const char *sql)
{
    sqlite3_stmt *statement;
    check(sqlite3_prepare_v2(database, sql, -1, &statement, NULL));
    return statement;
}

void execute(sqlite3_stmt *statement)
{
    int result = sqlite3_step(statement);
    if (result != SQLITE_DONE)
        check(result);
    check(sqlite3_reset(statement));
}

void open_database(const char *path, int write, int create)
{
    int flags = write ? SQLITE_OPEN_READWRITE : SQLITE_OPEN_READONLY;
    if (create)
        flags |= SQLITE_OPEN_CREATE;
    if (sqlite3_open_v2(path, &database, flags, NULL) != SQLITE_OK) {
        output_error(sqlite3_errmsg(database));
        fprintf(stderr, "flocate: %s: %s\n", path, sqlite3_errmsg(database));
        if (!create)
            fprintf(stderr, "Index files with flocate -i first.\n");
        exit(1);
    }
    check(sqlite3_busy_timeout(database, 5000));
}

void show_status(void)
{
    sqlite3_stmt *stats = prepare("SELECT count(DISTINCT path), count(*) FROM chunks");
    int result = sqlite3_step(stats);
    if (result != SQLITE_ROW)
        check(result);
    long long files = sqlite3_column_int64(stats, 0);
    long long chunks = sqlite3_column_int64(stats, 1);
    if (mode == HUMAN)
        printf("Database: %s\nFiles: %lld\nChunks: %lld\n", db_name(), files, chunks);
    else {
        begin_record("status", db_name());
        integer_field("files", files);
        integer_field("chunks", chunks);
        end_record();
    }
    check(sqlite3_finalize(stats));
}

void maintain_database(int integrity_check)
{
    if (integrity_check) {
        sqlite3_stmt *test = prepare("PRAGMA integrity_check");
        int result = sqlite3_step(test);
        if (result != SQLITE_ROW)
            check(result);
        if (strcmp((const char *)sqlite3_column_text(test, 0), "ok")) {
            fprintf(stderr, "%s\n", sqlite3_column_text(test, 0));
            output_error("integrity check failed");
            exit(1);
        }
        sqlite3_finalize(test);
        run("INSERT INTO chunks(chunks) VALUES('integrity-check')");
    } else {
        run("INSERT INTO chunks(chunks) VALUES('optimize'); PRAGMA optimize");
    }
    if (mode == HUMAN)
        printf("%s: ok\n", db_name());
    else {
        begin_record(integrity_check ? "check" : "optimize", db_name());
        string_field("status", "ok");
        end_record();
    }
}
