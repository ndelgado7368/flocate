#ifndef PATHS_H
#define PATHS_H

char *database_path(const char *selection, int global, int create, const char *fallback);
int list_databases(void);
int accepts_path(const char *path, const char *extensions);

#endif
