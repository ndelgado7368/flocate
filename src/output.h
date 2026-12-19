#ifndef OUTPUT_H
#define OUTPUT_H

enum output_mode { HUMAN, JSON, JSONL, CSV };
extern enum output_mode mode;
extern int truncated;
void begin_output(const char *query, int offset);
void output_database(const char *path);
void output_error(const char *message);
void begin_record(const char *type, const char *database);
void string_field(const char *key, const char *value);
void integer_field(const char *key, long long value);
void score_field(double value);
void end_record(void);
void finish_output(int status);

#endif
