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
#include <sys/stat.h>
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

int platform_get_root_dir(char* result, size_t max_len)
{
    if (result == NULL || max_len == 0) return 1;
    int n;
#ifdef _WIN32
    const char* homedir = getenv("USERPROFILE");
    if (homedir == NULL || homedir[0] == '\0') return 1;
    n = snprintf(result, max_len, "%s%sAppData%sLocal%sPNB", homedir, SEPARATOR, SEPARATOR, SEPARATOR);
#elif defined(__EMSCRIPTEN__)
#ifdef PNB_BETA_STORAGE
    n = snprintf(result, max_len, "/saves_beta");
#else
    n = snprintf(result, max_len, "/saves");
#endif
#else
    const char* homedir = getenv("HOME");
    if (homedir == NULL || homedir[0] == '\0') return 1;
    n = snprintf(result, max_len, "%s%s.pnb", homedir, SEPARATOR);
#endif
    return (n < 0 || (size_t)n >= max_len) ? 1 : 0;
}

int platform_path_for_people(const char* path, char* out, size_t max_len)
{
    if (out == NULL || max_len == 0) return 0;
    out[0] = '\0';
    if (path == NULL) return 0;
#if defined(__EMSCRIPTEN__)
    snprintf(out, max_len, "%s", path);
    return 0;
#else
#ifndef _WIN32
    const char* home = getenv("HOME");
    const size_t h = (home != NULL) ? strlen(home) : 0u;
    if (h > 0u && strncmp(path, home, h) == 0 && (path[h] == '/' || path[h] == '\0')) {
        snprintf(out, max_len, "~%s", path + h);
        return 1;
    }
#endif
    snprintf(out, max_len, "%s", path);
    return 1;
#endif
}

static int join_root_subpath(char* result, size_t max_len, const char* subpath)
{
    if (result == NULL || max_len == 0 || subpath == NULL) return 1;
    char root[PATH_MAX_LENGTH];
    if (platform_get_root_dir(root, sizeof(root)) != 0) return 1;
    int n = snprintf(result, max_len, "%s%s%s", root, SEPARATOR, subpath);
    return (n < 0 || (size_t)n >= max_len) ? 1 : 0;
}

static int make_single_dir(const char* path)
{
#ifdef _WIN32
    if (!CreateDirectoryA(path, NULL)) {
        DWORD err = GetLastError();
        if (err != ERROR_ALREADY_EXISTS) return 1;
    }
    return 0;
#else
    if (mkdir(path, S_IRWXU | S_IRWXG | S_IROTH | S_IXOTH) == -1) {
        if (errno != EEXIST) return 1;
    }
    return 0;
#endif
}

int platform_ensure_dir(const char* dir_path)
{
    if (dir_path == NULL || dir_path[0] == '\0') return 1;
    char buf[PATH_MAX_LENGTH];
    int n = snprintf(buf, sizeof(buf), "%s", dir_path);
    if (n <= 0 || (size_t)n >= sizeof(buf)) return 1;

    size_t start = 0;
#ifdef _WIN32
    if (buf[0] != '\0' && buf[1] == ':') start = 2;
#endif
    if (buf[start] == '/' || buf[start] == '\\') start++;

    for (size_t i = start; buf[i] != '\0'; i++) {
        if (buf[i] == '/' || buf[i] == '\\') {
            char saved = buf[i];
            buf[i] = '\0';
            if (buf[0] != '\0' && make_single_dir(buf) != 0) return 1;
            buf[i] = saved;
        }
    }
    return make_single_dir(buf);
}

int platform_get_profile_clubs_dir(char* result, size_t max_len)
{
    return join_root_subpath(result, max_len, "profile" SEPARATOR "clubs");
}

int platform_get_profile_seasons_dir(char* result, size_t max_len)
{
    return join_root_subpath(result, max_len, "profile" SEPARATOR "seasons");
}

int platform_get_profile_champions_dir(char* result, size_t max_len)
{
    return join_root_subpath(result, max_len, "profile" SEPARATOR "champions");
}

int platform_get_device_dir(char* result, size_t max_len)
{
    return join_root_subpath(result, max_len, "device");
}

int platform_get_controls_path(char* result, size_t max_len)
{
    return join_root_subpath(result, max_len, "device" SEPARATOR "controls.cfg");
}

int platform_get_settings_path(char* result, size_t max_len)
{
    return join_root_subpath(result, max_len, "device" SEPARATOR "settings.cfg");
}

int platform_get_resume_path(char* result, size_t max_len)
{
    return join_root_subpath(result, max_len, "device" SEPARATOR "resume.bin");
}

int platform_get_diagnostics_dir(char* result, size_t max_len)
{
    return join_root_subpath(result, max_len, "device" SEPARATOR "diagnostics");
}

int platform_get_diagnostics_log_path(char* result, size_t max_len)
{
    return join_root_subpath(result, max_len, "device" SEPARATOR "diagnostics" SEPARATOR "log.txt");
}

int platform_get_invariant_dump_path(char* result, size_t max_len)
{
    return join_root_subpath(result, max_len, "device" SEPARATOR "diagnostics" SEPARATOR "invariant.json");
}

int platform_get_export_dir(char* result, size_t max_len)
{
    return join_root_subpath(result, max_len, "export");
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

static int list_xml_files_impl(const char* dir_path, char out_names[][256], int max_files, int skip_teams_xml)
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
        if (fd.cFileName[0] == '.' || !ends_with_xml_ci(fd.cFileName)) continue;
        if (skip_teams_xml && is_teams_xml_name(fd.cFileName)) continue;
        if (strlen(fd.cFileName) >= 256u) continue;
        strcpy(out_names[count++], fd.cFileName);
    } while (count < max_files && FindNextFileA(h, &fd));
    FindClose(h);
#else
    DIR* dir = opendir(dir_path);
    if (dir == NULL) return 0;
    for (struct dirent* ent = readdir(dir); ent != NULL && count < max_files; ent = readdir(dir)) {
        const char* name = ent->d_name;
        if (name[0] == '.' || !ends_with_xml_ci(name)) continue;
        if (skip_teams_xml && is_teams_xml_name(name)) continue;
        if (strlen(name) >= 256u) continue;
        strcpy(out_names[count++], name);
    }
    closedir(dir);
#endif
    sort_name_list(out_names, count);
    return count;
}

int platform_list_xml_files(const char* dir_path, char out_names[][256], int max_files)
{
    return list_xml_files_impl(dir_path, out_names, max_files, 1);
}

int platform_list_dir_xml_files(const char* dir_path, char out_names[][256], int max_files)
{
    return list_xml_files_impl(dir_path, out_names, max_files, 0);
}

long long platform_file_mtime(const char* path)
{
    if (path == NULL || path[0] == '\0') return 0;
    struct stat st;
    if (stat(path, &st) != 0) return 0;
    return (long long)st.st_mtime;
}

int platform_get_staging_path(char* result, size_t max_len, const char* path)
{
#ifdef _WIN32
    unsigned long pid = GetCurrentProcessId();
#elif defined(__EMSCRIPTEN__)
    // Async IndexedDB commits can overlap on the same path; give each commit its own staging file.
    static unsigned long seq = 0;
    unsigned long pid = ++seq;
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

FileWriteStatus platform_commit_after_pending(const char* path, const char* source)
{
#ifdef __EMSCRIPTEN__
    /* clang-format off */
    return EM_ASM_INT({
        return Module.pnbCommitAfterPending(UTF8ToString($0), $1 ? UTF8ToString($1) : null, $2, $3, $4);
    }, path, source, WRITE_COMPLETE, WRITE_PENDING, WRITE_FAILED);
    /* clang-format on */
#else
    return platform_commit_file(path, source);
#endif
}

int platform_record_id_is_valid(const char* id)
{
    if (id == NULL || id[0] == '\0' || id[0] == '.' || strlen(id) >= RECORD_ID_MAX) return 0;
    for (const unsigned char* c = (const unsigned char*)id; *c != '\0'; c++) {
        // Separators, drives, wildcards and what else Windows forbids in a name; the rule is one on every build, so a
        // record that loads on one loads on all.
        if (*c < 0x20 || strchr("/\\:*?\"<>|", *c) != NULL) return 0;
    }
    return 1;
}

int platform_record_path(char* out, size_t max_len, const char* dir, const char* id)
{
    if (out == NULL || dir == NULL || dir[0] == '\0' || !platform_record_id_is_valid(id)) return 1;
    const int n = snprintf(out, max_len, "%s/%s.xml", dir, id);
    return (n < 0 || (size_t)n >= max_len) ? 1 : 0;
}

int platform_stage_record(
    char out_path[PATH_MAX], char out_staged[PATH_MAX], const char* dir, const char* id, RecordWriter write,
    const void* record
)
{
    if (platform_record_path(out_path, PATH_MAX, dir, id) != 0 || platform_ensure_dir(dir) != 0 ||
        platform_get_staging_path(out_staged, PATH_MAX, out_path) != 0) {
        return 1;
    }
    if (write(record, out_staged) != 0) {
        remove(out_staged);
        return 1;
    }
    return 0;
}

FileWriteStatus platform_write_record(const char* dir, const char* id, RecordWriter write, const void* record)
{
    char path[PATH_MAX], staged[PATH_MAX];
    if (platform_stage_record(path, staged, dir, id, write, record) != 0) return WRITE_FAILED;
    return platform_commit_file(path, staged);
}

int platform_export_file(const char* filename, const char* content, size_t len, char* out_path, size_t out_path_size)
{
    if (filename == NULL || filename[0] == '\0' || content == NULL) return -1;
#ifdef __EMSCRIPTEN__
    /* clang-format off */
    int ok = EM_ASM_INT({
        try {
            var name = UTF8ToString($0);
            var bytes = HEAPU8.slice($1, $1 + $2);
            var blob = new Blob([bytes], {type: "application/octet-stream"});
            var url = URL.createObjectURL(blob);
            var a = document.createElement("a");
            a.href = url;
            a.download = name;
            document.body.appendChild(a);
            a.click();
            document.body.removeChild(a);
            setTimeout(function() { URL.revokeObjectURL(url); }, 1000);
            return 0;
        } catch (e) {
            console.error("PNB: export failed", e);
            return -1;
        }
    }, filename, content, (int)len);
/* clang-format on */
if (ok != 0) return -1;
if (out_path && out_path_size > 0) snprintf(out_path, out_path_size, "%s", filename);
return 0;
#else
    char dir[PATH_MAX_LENGTH];
    char path[PATH_MAX_LENGTH];
    char staged[PATH_MAX_LENGTH];
    if (platform_get_export_dir(dir, sizeof(dir)) != 0 || platform_ensure_dir(dir) != 0) return -1;
    int n = snprintf(path, sizeof(path), "%s%s%s", dir, SEPARATOR, filename);
    if (n <= 0 || (size_t)n >= sizeof(path)) return -1;
    if (platform_get_staging_path(staged, sizeof(staged), path) != 0) return -1;

    FILE* fp = fopen(staged, "wb");
    if (!fp) return -1;
    int bad = (len > 0u && fwrite(content, 1, len, fp) != len);
    if (fclose(fp) != 0 || bad) {
        remove(staged);
        return -1;
    }
    if (platform_commit_file(path, staged) == WRITE_FAILED) return -1;
    if (out_path && out_path_size > 0) snprintf(out_path, out_path_size, "%s", path);
    return 0;
#endif
}

int platform_request_import_club(void)
{
#ifdef __EMSCRIPTEN__
    /* clang-format off */
    EM_ASM({
        var input = document.createElement("input");
        input.type = "file";
        input.accept = ".xml,application/xml,text/xml";
        input.onchange = function() {
            var file = input.files && input.files[0];
            if (!file) {
                Module._pnb_pending_import_cancelled = 1;
                return;
            }
            var reader = new FileReader();
            reader.onload = function() {
                if (typeof reader.result === "string") {
                    Module._pnb_pending_import = reader.result;
                }
            };
            reader.onerror = function() {
                Module._pnb_pending_import_cancelled = 1;
            };
            reader.readAsText(file, "UTF-8");
        };
        input.addEventListener("cancel", function() {
            Module._pnb_pending_import_cancelled = 1;
        });
        Module._pnb_pending_import = null;
        Module._pnb_pending_import_cancelled = 0;
        input.click();
    });
    /* clang-format on */
    return 0;
#else
    return 1;
#endif
}

int platform_take_imported_club(char* out_buf, size_t max_len)
{
    if (out_buf == NULL || max_len == 0) return 0;
#ifdef __EMSCRIPTEN__
    /* clang-format off */
    return EM_ASM_INT({
        if (Module._pnb_pending_import) {
            var text = Module._pnb_pending_import;
            Module._pnb_pending_import = null;
            Module._pnb_pending_import_cancelled = 0;
            stringToUTF8(text, $0, $1);
            return 1;
        }
        if (Module._pnb_pending_import_cancelled) {
            Module._pnb_pending_import_cancelled = 0;
            return -1;
        }
        return 0;
    }, out_buf, (int)max_len);
    /* clang-format on */
#else
    (void)out_buf;
    (void)max_len;
    return 0;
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
