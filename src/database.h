#ifndef DATABASE_H
#define DATABASE_H

#include <sqlite3.h>

extern sqlite3 *database;

void open_database(const char *path, int write, int create);
const char *db_name(void);
void check(int result);
void run(const char *sql);
sqlite3_stmt *prepare(const char *sql);
void execute(sqlite3_stmt *statement);
void show_status(void);
void maintain_database(int integrity_check);

#endif
