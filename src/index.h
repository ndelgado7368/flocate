#ifndef FLOCATE_INDEX_H
#define FLOCATE_INDEX_H

struct index_options {
    int chunk_size;
    int chunk_lines;
    long long max_file_size;
    int updating;
    const char *extensions;
};

void create_index(void);
int build_index(char **files, int reset, int prune, const struct index_options *options);
int remove_files(char **files);

#endif
