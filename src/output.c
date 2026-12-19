#include "output.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum output_mode mode;
int truncated;
static int returned, finished, fields, started;
static char *database_name;
static const char *error_message = "command failed";

static int utf8_length(const unsigned char *p)
{
    int n = *p < 0xc2 ? 0 : *p < 0xe0 ? 2 : *p < 0xf0 ? 3 : *p <= 0xf4 ? 4 : 0;
    for (int i = 1; i < n; i++)
        if ((p[i] & 0xc0) != 0x80)
            return 0;
    if ((*p == 0xe0 && p[1] < 0xa0) || (*p == 0xed && p[1] >= 0xa0) ||
        (*p == 0xf0 && p[1] < 0x90) || (*p == 0xf4 && p[1] >= 0x90))
        return 0;
    return n;
}

static void quote(const char *text)
{
    if (!text) {
        if (mode != CSV)
            fputs("null", stdout);
        return;
    }
    putchar('"');
    const unsigned char *p = (const unsigned char *)text;
    while (*p) {
        if (*p >= 128) {
            int length = utf8_length(p);
            if (length) {
                fwrite(p, 1, length, stdout);
                p += length;
            } else {
                fputs("\357\277\275", stdout);
                p++;
            }
            continue;
        }
        if (mode != CSV && *p < 32)
            printf("\\u%04x", *p);
        else {
            if (*p == '"' || (*p == '\\' && mode != CSV))
                putchar(mode == CSV ? '"' : '\\');
            putchar(*p);
        }
        p++;
    }
    putchar('"');
}

static void field(const char *key)
{
    if (fields++)
        putchar(',');
    if (mode != CSV)
        printf("\"%s\":", key);
}

void string_field(const char *key, const char *value)
{
    field(key);
    quote(value);
}

void integer_field(const char *key, long long value)
{
    field(key);
    printf("%lld", value);
}

void score_field(double value)
{
    field("score");
    printf("%.17g", value);
}

void begin_record(const char *type, const char *database)
{
    fields = 0;
    if (mode != CSV) {
        if (mode == JSON && returned)
            putchar(',');
        putchar('{');
        if (mode == JSONL)
            integer_field("schema_version", 1);
        string_field("type", type);
    }
    if (database)
        string_field("database", database);
}

void end_record(void)
{
    if (mode != CSV)
        putchar('}');
    if (mode != JSON) {
        putchar('\n');
        fflush(stdout);
    }
    returned++;
}

void output_error(const char *message)
{
    error_message = message;
}

void output_database(const char *path)
{
    if (mode == JSON && path) {
        database_name = malloc(strlen(path) + 1);
        if (database_name)
            strcpy(database_name, path);
    }
}

void finish_output(int status)
{
    if (finished)
        return;
    if (!started)
        begin_output(NULL, 0);
    finished = 1;
    if (mode == JSON) {
        fputs("],\"database\":", stdout);
        quote(database_name);
        free(database_name);
        printf(",\"returned\":%d,\"has_more\":%s,\"error\":", returned, truncated ? "true" : "false");
        quote(status ? error_message : NULL);
        puts("}");
    } else if (mode == JSONL && status) {
        begin_record("error", NULL);
        string_field("message", error_message);
        end_record();
    }
}

static void failed_output(void)
{
    finish_output(1);
}

void begin_output(const char *query, int offset)
{
    started = 1;
    if (mode == CSV) {
        puts("database,path,chunk_id,line,page,score,snippet,matching_chunks,context");
        return;
    }
    if (mode == JSON) {
        fputs("{\"schema_version\":1,\"query\":", stdout);
        quote(query);
        printf(",\"offset\":%d,\"results\":[", offset);
    }
    if (mode != HUMAN)
        atexit(failed_output);
}
