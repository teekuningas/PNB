#include "settings.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform.h"

static void trim_whitespace(char* text)
{
    char* start = text;
    while (*start != '\0' && isspace((unsigned char)*start))
        start++;
    if (start != text) memmove(text, start, strlen(start) + 1u);
    size_t len = strlen(text);
    while (len > 0u && isspace((unsigned char)text[len - 1u]))
        text[--len] = '\0';
}

int settings_load_file(const char* path, DeviceSettings* out)
{
    if (!out) return -1;
    const DeviceSettings defaults = {.has_language = 0, .language = LANG_FI};
    if (!path || path[0] == '\0') {
        *out = defaults;
        return 0;
    }

    FILE* fp = fopen(path, "r");
    if (!fp) {
        if (errno == ENOENT) {
            *out = defaults;
            return 0;
        }
        return -1;
    }

    DeviceSettings parsed = defaults;
    int version = SETTINGS_SCHEMA_VERSION;
    char line[256];
    int first = 1;
    while (fgets(line, (int)sizeof(line), fp) != NULL) {
        char* p = line;
        if (first && (unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF) {
            p += 3;
        }
        first = 0;
        trim_whitespace(p);
        if (p[0] == '\0' || p[0] == '#' || p[0] == ';') continue;

        char* eq = strchr(p, '=');
        if (!eq) continue;
        *eq = '\0';
        char* key = p;
        char* val = eq + 1;
        trim_whitespace(key);
        trim_whitespace(val);

        if (strcmp(key, "version") == 0) {
            char* end = NULL;
            long v = strtol(val, &end, 10);
            if (end != val && *end == '\0' && v > 0) version = (int)v;
        } else if (strcmp(key, "language") == 0) {
            Language lang;
            if (i18n_parse_language(val, &lang)) {
                parsed.has_language = 1;
                parsed.language = lang;
            }
        }
    }
    fclose(fp);

    if (version > SETTINGS_SCHEMA_VERSION) return -1;
    *out = parsed;
    return 0;
}

int settings_save_file(const char* path, const DeviceSettings* settings)
{
    if (!path || path[0] == '\0' || !settings) return -1;
    FILE* fp = fopen(path, "w");
    if (!fp) return -1;

    const char* lang_code = (settings->language == LANG_EN) ? "en" : "fi";
    fprintf(fp, "# PNB device settings\n");
    fprintf(fp, "version = %d\n", SETTINGS_SCHEMA_VERSION);
    fprintf(fp, "language = %s\n", lang_code);

    int bad = ferror(fp);
    if (fclose(fp) != 0 || bad) return -1;
    return 0;
}

int settings_persist_language(Language lang)
{
    char dir[PATH_MAX], path[PATH_MAX], staged[PATH_MAX];
    if (platform_get_device_dir(dir, sizeof(dir)) != 0 || platform_ensure_dir(dir) != 0) return -1;
    if (platform_get_settings_path(path, sizeof(path)) != 0) return -1;
    if (platform_get_staging_path(staged, sizeof(staged), path) != 0) return -1;

    const DeviceSettings settings = {.has_language = 1, .language = lang};
    if (settings_save_file(staged, &settings) != 0) {
        remove(staged);
        return -1;
    }
    return platform_commit_file(path, staged) == WRITE_FAILED ? -1 : 0;
}
