#ifndef _WIN32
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
#define PATH_MAX_LENGTH PATH_MAX
#define SEPARATOR "\\"
#elif defined(__EMSCRIPTEN__)
#include <emscripten.h>
#include <sys/stat.h>
#define PATH_MAX_LENGTH PATH_MAX
#else
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#define PATH_MAX_LENGTH PATH_MAX
#define SEPARATOR "/"
#endif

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
        result, max_len, "%s%sAppData%sLocal%sPNB%ssaves%scup_%d.xml", homedir, SEPARATOR, SEPARATOR, SEPARATOR,
        SEPARATOR, SEPARATOR, slot
    );
#elif defined(__EMSCRIPTEN__)
    snprintf_result = snprintf(result, max_len, "/saves/cup_%d.xml", slot);
#else
    char* homedir = getenv("HOME");
    if (homedir == NULL) {
        fprintf(stderr, "Error: Could not get HOME directory\n");
        return 1;
    }

    snprintf_result =
        snprintf(result, max_len, "%s%s.pnb%ssaves%scup_%d.xml", homedir, SEPARATOR, SEPARATOR, SEPARATOR, slot);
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

void platform_sync_saves(void)
{
#ifdef __EMSCRIPTEN__
    /* clang-format off */
    EM_ASM({
        if (typeof FS === "undefined" || !Module._pnb_idbfs_ready) return;
        if (Module._pnb_sync_in_flight) {
            Module._pnb_sync_pending = true;
            return;
        }
        var flush = function() {
            Module._pnb_sync_in_flight = true;
            Module._pnb_sync_pending = false;
            FS.syncfs(false, function(err) {
                Module._pnb_sync_in_flight = false;
                if (err) {
                    console.warn("PNB: failed to persist saves to IndexedDB:", err);
                }
                if (Module._pnb_sync_pending) {
                    flush();
                }
            });
        };
        flush();
    });
    /* clang-format on */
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
