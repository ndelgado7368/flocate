#ifndef SEARCH_H
#define SEARCH_H

#include <stdio.h>
#include <time.h>

struct search_options {
    int limit, context, open_rank, offset, grouped, live;
    long long chunk_id, size_bytes;
    time_t modified_since;
    const char *path_filter, *excluded, *size_filter, *extensions, *editor;
};

extern struct search_options search_options;

void show_files(const char *pattern);
void browse(FILE *page);
void print_path(FILE *output, const char *path);
int search(FILE *output, const char *query);
void reload_search(FILE *output, const char *query, const char *path);

#endif
