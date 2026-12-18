#ifndef _WIN32
#define _DEFAULT_SOURCE
#define _POSIX_C_SOURCE 199309L
#endif

#include "platform.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#define PATH_MAX_LENGTH PATH_MAX
#define SEPARATOR "\\"
#elif defined(__EMSCRIPTEN__)
#include <dirent.h>
#include <emscripten.h>
#include <sys/stat.h>
#include <unistd.h>
#define PATH_MAX_LENGTH PATH_MAX
#define SEPARATOR "/"
#else
#include <dirent.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#define PATH_MAX_LENGTH PATH_MAX
#define SEPARATOR "/"
#endif

int platform_random_bytes(unsigned char* bytes, size_t count)
{
    if (!bytes || count > 256u) return -1;
#ifdef _WIN32
    return BCryptGenRandom(NULL, bytes, (ULONG)count, BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0 ? 0 : -1;
#else
    return getentropy(bytes, count);
#endif
}

int platform_ensure_save_dir(void)
{
#ifdef _WIN32
    char* homedir = getenv("USERPROFILE");
    if (homedir == NULL) {
        fprintf(stderr, "Error: Could not get user profile directory\n");
        return 1;
    }

    char pnbPath[PATH_MAX_LENGTH];
    int result =
        snprintf(pnbPath, sizeof(pnbPath), "%s%sAppData%sLocal%sPNB", homedir, SEPARATOR, SEPARATOR, SEPARATOR);
    if (result < 0 || result >= (int)sizeof(pnbPath)) {
        fprintf(stderr, "Error: Path too long for PNB directory\n");
        return 1;
    }

    if (!CreateDirectory(pnbPath, NULL)) {
        DWORD err = GetLastError();
        if (err != ERROR_ALREADY_EXISTS) {
            fprintf(stderr, "Failed to create directory %s: %lu\n", pnbPath, err);
            return 1;
        }
    }

    char savesPath[PATH_MAX_LENGTH];
    result = snprintf(savesPath, sizeof(savesPath), "%s%ssaves", pnbPath, SEPARATOR);
    if (result < 0 || result >= (int)sizeof(savesPath)) {
        fprintf(stderr, "Error: Path too long for saves directory\n");
        return 1;
    }

    if (!CreateDirectory(savesPath, NULL)) {
        DWORD err = GetLastError();
        if (err != ERROR_ALREADY_EXISTS) {
            fprintf(stderr, "Failed to create saves directory %s: %lu\n", savesPath, err);
            return 1;
        }
    }
#elif defined(__EMSCRIPTEN__)
    if (mkdir("/saves", S_IRWXU | S_IRWXG | S_IROTH | S_IXOTH) == -1) {
        if (errno != EEXIST) {
            fprintf(stderr, "Failed to create /saves directory: %s\n", strerror(errno));
            return 1;
        }
    }
#else
    char* homedir = getenv("HOME");
    if (homedir == NULL) {
        fprintf(stderr, "Error: Could not get HOME directory\n");
        return 1;
    }

    char pnbPath[PATH_MAX_LENGTH];
    int result = snprintf(pnbPath, sizeof(pnbPath), "%s%s.pnb", homedir, SEPARATOR);
    if (result < 0 || result >= (int)sizeof(pnbPath)) {
        fprintf(stderr, "Error: Path too long for .pnb directory\n");
        return 1;
    }

    if (mkdir(pnbPath, S_IRWXU | S_IRWXG | S_IROTH | S_IXOTH) == -1) {
        if (errno != EEXIST) {
            fprintf(stderr, "Failed to create directory %s: %s\n", pnbPath, strerror(errno));
            return 1;
        }
    }

    char savesPath[PATH_MAX_LENGTH];
    result = snprintf(savesPath, sizeof(savesPath), "%s%ssaves", pnbPath, SEPARATOR);
    if (result < 0 || result >= (int)sizeof(savesPath)) {
        fprintf(stderr, "Error: Path too long for saves directory\n");
        return 1;
    }

    if (mkdir(savesPath, S_IRWXU | S_IRWXG | S_IROTH | S_IXOTH) == -1) {
        if (errno != EEXIST) {
            fprintf(stderr, "Failed to create saves directory %s: %s\n", savesPath, strerror(errno));
            return 1;
        }
    }
#endif

    return 0;
}

int platform_get_save_path(char* result, size_t max_len, int slot)
{
    if (result == NULL || max_len == 0) {
        return 1;
    }

    int snprintf_result;
#ifdef _WIN32
    char* homedir = getenv("USERPROFILE");
    if (homedir == NULL) {
        fprintf(stderr, "Error: Could not get user profile directory\n");
        return 1;
    }

    snprintf_result = snprintf(
        result, max_len, "%s%sAppData%sLocal%sPNB%ssaves%sseason_%d.xml", homedir, SEPARATOR, SEPARATOR, SEPARATOR,
        SEPARATOR, SEPARATOR, slot
    );
#elif defined(__EMSCRIPTEN__)
    snprintf_result = snprintf(result, max_len, "/saves/season_%d.xml", slot);
#else
    char* homedir = getenv("HOME");
    if (homedir == NULL) {
        fprintf(stderr, "Error: Could not get HOME directory\n");
        return 1;
    }

    snprintf_result =
        snprintf(result, max_len, "%s%s.pnb%ssaves%sseason_%d.xml", homedir, SEPARATOR, SEPARATOR, SEPARATOR, slot);
#endif

    if (snprintf_result < 0 || (size_t)snprintf_result >= max_len) {
        fprintf(stderr, "Error: Save file path too long\n");
        return 1;
    }

    return 0;
}

int platform_get_debug_log_path(char* result, size_t max_len)
{
    if (result == NULL || max_len == 0) {
        return 1;
    }

#ifdef __EMSCRIPTEN__
    (void)result;
    (void)max_len;
    return 1;
#elif defined(_WIN32)
    char* homedir = getenv("USERPROFILE");
    if (homedir == NULL) {
        return 1;
    }
    int n = snprintf(
        result, max_len, "%s%sAppData%sLocal%sPNB%sdebug.log", homedir, SEPARATOR, SEPARATOR, SEPARATOR, SEPARATOR
    );
    if (n < 0 || (size_t)n >= max_len) {
        return 1;
    }
    return 0;
#else
    char* homedir = getenv("HOME");
    if (homedir == NULL) {
        return 1;
    }
    int n = snprintf(result, max_len, "%s%s.pnb%sdebug.log", homedir, SEPARATOR, SEPARATOR);
    if (n < 0 || (size_t)n >= max_len) {
        return 1;
    }
    return 0;
#endif
}

int platform_get_hall_of_fame_path(char* result, size_t max_len)
{
    if (result == NULL || max_len == 0) {
        return 1;
    }

    int n;
#ifdef _WIN32
    char* homedir = getenv("USERPROFILE");
    if (homedir == NULL) return 1;
    n = snprintf(
        result, max_len, "%s%sAppData%sLocal%sPNB%shall_of_fame.xml", homedir, SEPARATOR, SEPARATOR, SEPARATOR,
        SEPARATOR
    );
#elif defined(__EMSCRIPTEN__)
    n = snprintf(result, max_len, "/saves/hall_of_fame.xml");
#else
    char* homedir = getenv("HOME");
    if (homedir == NULL) return 1;
    n = snprintf(result, max_len, "%s%s.pnb%shall_of_fame.xml", homedir, SEPARATOR, SEPARATOR);
#endif
    if (n < 0 || (size_t)n >= max_len) {
        return 1;
    }
    return 0;
}

int platform_get_teams_dir(char* result, size_t max_len)
{
    if (result == NULL || max_len == 0) {
        return 1;
    }

    int n;
#ifdef _WIN32
    char* homedir = getenv("USERPROFILE");
    if (homedir == NULL) return 1;
    n = snprintf(
        result, max_len, "%s%sAppData%sLocal%sPNB%steams", homedir, SEPARATOR, SEPARATOR, SEPARATOR, SEPARATOR
    );
#elif defined(__EMSCRIPTEN__)
    n = snprintf(result, max_len, "/saves/teams");
#else
    char* homedir = getenv("HOME");
    if (homedir == NULL) return 1;
    n = snprintf(result, max_len, "%s%s.pnb%steams", homedir, SEPARATOR, SEPARATOR);
#endif
    if (n < 0 || (size_t)n >= max_len) {
        return 1;
    }
    return 0;
}

int platform_ensure_teams_dir(void)
{
    if (platform_ensure_save_dir() != 0) {
        return 1;
    }
    char teams_dir[PATH_MAX_LENGTH];
    if (platform_get_teams_dir(teams_dir, sizeof(teams_dir)) != 0) {
        return 1;
    }
#ifdef _WIN32
    if (!CreateDirectory(teams_dir, NULL)) {
        DWORD err = GetLastError();
        if (err != ERROR_ALREADY_EXISTS) {
            fprintf(stderr, "Failed to create teams directory %s: %lu\n", teams_dir, err);
            return 1;
        }
    }
#else
    if (mkdir(teams_dir, S_IRWXU | S_IRWXG | S_IROTH | S_IXOTH) == -1) {
        if (errno != EEXIST) {
            fprintf(stderr, "Failed to create teams directory %s: %s\n", teams_dir, strerror(errno));
            return 1;
        }
    }
#endif
    return 0;
}

int platform_get_controls_path(char* result, size_t max_len)
{
    if (result == NULL || max_len == 0) {
        return 1;
    }

    int n;
#ifdef _WIN32
    char* homedir = getenv("USERPROFILE");
    if (homedir == NULL) return 1;
    n = snprintf(
        result, max_len, "%s%sAppData%sLocal%sPNB%scontrols.cfg", homedir, SEPARATOR, SEPARATOR, SEPARATOR, SEPARATOR
    );
#elif defined(__EMSCRIPTEN__)
    n = snprintf(result, max_len, "/saves/controls.cfg");
#else
    char* homedir = getenv("HOME");
    if (homedir == NULL) return 1;
    n = snprintf(result, max_len, "%s%s.pnb%scontrols.cfg", homedir, SEPARATOR, SEPARATOR);
#endif
    if (n < 0 || (size_t)n >= max_len) {
        return 1;
    }
    return 0;
}

static int ends_with_xml_ci(const char* name)
{
    if (!name) return 0;
    size_t len = strlen(name);
    if (len < 5u) return 0;
    const char* ext = name + len - 4u;
    return (ext[0] == '.' && (ext[1] == 'x' || ext[1] == 'X') && (ext[2] == 'm' || ext[2] == 'M') &&
            (ext[3] == 'l' || ext[3] == 'L'))
               ? 1
               : 0;
}

static int is_teams_xml_name(const char* name)
{
    if (!name) return 0;
    return (strcmp(name, "teams.xml") == 0 || strcmp(name, "TEAMS.XML") == 0) ? 1 : 0;
}

static void sort_name_list(char names[][256], int count)
{
    for (int i = 1; i < count; i++) {
        char tmp[256];
        memcpy(tmp, names[i], sizeof(tmp));
        int j = i - 1;
        while (j >= 0 && strcmp(names[j], tmp) > 0) {
            memcpy(names[j + 1], names[j], sizeof(tmp));
            j--;
        }
        memcpy(names[j + 1], tmp, sizeof(tmp));
    }
}

int platform_list_xml_files(const char* dir_path, char out_names[][256], int max_files)
{
    if (dir_path == NULL || dir_path[0] == '\0' || out_names == NULL || max_files <= 0) {
        return 0;
    }

    int count = 0;
#ifdef _WIN32
    char pattern[PATH_MAX_LENGTH];
    int n = snprintf(pattern, sizeof(pattern), "%s%s*.xml", dir_path, SEPARATOR);
    if (n < 0 || n >= (int)sizeof(pattern)) return 0;

    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) continue;
        if (fd.cFileName[0] == '.' || is_teams_xml_name(fd.cFileName) || !ends_with_xml_ci(fd.cFileName)) continue;
        if (strlen(fd.cFileName) >= 256u) continue;
        strcpy(out_names[count++], fd.cFileName);
    } while (count < max_files && FindNextFileA(h, &fd));
    FindClose(h);
#else
    DIR* dir = opendir(dir_path);
    if (dir == NULL) return 0;
    for (struct dirent* ent = readdir(dir); ent != NULL && count < max_files; ent = readdir(dir)) {
        const char* name = ent->d_name;
        if (name[0] == '.' || is_teams_xml_name(name) || !ends_with_xml_ci(name)) continue;
        if (strlen(name) >= 256u) continue;
        strcpy(out_names[count++], name);
    }
    closedir(dir);
#endif
    sort_name_list(out_names, count);
    return count;
}

int platform_get_staging_path(char* result, size_t max_len, const char* path)
{
#ifdef _WIN32
    unsigned long pid = GetCurrentProcessId();
#elif defined(__EMSCRIPTEN__)
    unsigned long pid = 0; // Each tab has its own memory filesystem.
#else
    unsigned long pid = (unsigned long)getpid();
#endif
    int n = snprintf(result, max_len, "%s.%lu.tmp", path, pid);
    return n < 0 || (size_t)n >= max_len;
}

FileWriteStatus platform_file_status(const char* path)
{
#ifdef __EMSCRIPTEN__
    /* clang-format off */
    return EM_ASM_INT({
        const write = Module.pnbWrites.get(UTF8ToString($0));
        return write ? write.status : $1;
    }, path, WRITE_FAILED);
    /* clang-format on */
#else
    (void)path;
    return WRITE_COMPLETE;
#endif
}

FileWriteStatus platform_commit_file(const char* path, const char* source)
{
#ifdef __EMSCRIPTEN__
    /* clang-format off */
    return EM_ASM_INT({
        return Module.pnbCommitFile(UTF8ToString($0), $1 ? UTF8ToString($1) : null, $2, $3, $4);
    }, path, source, WRITE_COMPLETE, WRITE_PENDING, WRITE_FAILED);
    /* clang-format on */
#else
    if (!source) return remove(path) == 0 || errno == ENOENT ? WRITE_COMPLETE : WRITE_FAILED;
    if (strcmp(path, source) == 0) return WRITE_COMPLETE;
#ifdef _WIN32
    if (MoveFileExA(source, path, MOVEFILE_REPLACE_EXISTING)) return WRITE_COMPLETE;
#else
    if (rename(source, path) == 0) return WRITE_COMPLETE;
#endif
    remove(source);
    return WRITE_FAILED;
#endif
}

void platform_sleep_ms(unsigned int milliseconds)
{
    if (milliseconds == 0) {
        return;
    }
#ifdef _WIN32
    Sleep((DWORD)milliseconds);
#elif defined(__EMSCRIPTEN__)
    (void)milliseconds;
#else
    struct timespec req;
    req.tv_sec = (time_t)(milliseconds / 1000u);
    req.tv_nsec = (long)((milliseconds % 1000u) * 1000000u);
    nanosleep(&req, NULL);
#endif
}
