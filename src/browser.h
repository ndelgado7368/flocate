#ifndef BROWSER_H
#define BROWSER_H

#include <stdio.h>

void add_result(FILE *output, const char *database, const char *path,
                long long line, int page, const char *location, const char *snippet);
typedef void (*reload_fn)(FILE *, const char *, const char *);
int browse_results(FILE *output, const char *editor, int context,
                   reload_fn reload, const char *query, int grouped);

#endif
