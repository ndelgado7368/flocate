#ifndef CONFIG_H
#define CONFIG_H

typedef void (*setting_handler)(const char *key, const char *value);
void read_config(setting_handler setting, setting_handler extractor);
char *expand_argument(const char *text, const char *path, long long line, int page);

#endif
