#ifndef EXTRACT_H
#define EXTRACT_H

#include <stdio.h>

struct extractor;
void load_extractors(void);
void show_formats(void);
void report_missing(void);
struct extractor *extractor_for(const char *path);
FILE *open_text(const char *path, struct extractor *extractor, int *missing);
int contains_pages(FILE *text);

#endif
