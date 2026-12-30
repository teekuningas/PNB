#ifndef PLATFORM_H
#define PLATFORM_H

#include <limits.h>
#include <stddef.h>

#ifndef PATH_MAX
#ifdef _WIN32
#define PATH_MAX 260
#else
#define PATH_MAX 4096
#endif
#endif

// Read up to 256 bytes of system randomness, independent of the game's seeded streams.
int platform_random_bytes(unsigned char* bytes, size_t count);

// Base directory holding profile/, device/, and export/:
//   ~/.pnb on Linux, %USERPROFILE%\AppData\Local\PNB on Windows, /saves on WebAssembly.
// Returns 0 on success, 1 on failure.
int platform_get_root_dir(char* result, size_t max_len);

// A stored path as a person reads it, for a screen to show: natively, beneath the home folder it begins with "~" (on
// Linux; Windows keeps its own spelling). Returns 1 where storage is a folder a person can open, 0 in the browser,
// whose storage is no such place and whose `path` is copied as it is.
int platform_path_for_people(const char* path, char* out, size_t max_len);

// Recursively ensures `dir_path` exists (equivalent to mkdir -p). Returns 0 on success, 1 on failure.
int platform_ensure_dir(const char* dir_path);

// Unified relative paths across every build:
//   <root>/profile/clubs        one file per club (<club-id>.xml) or removal tombstone
//   <root>/profile/seasons      one file per Season (<season-id>.xml)
//   <root>/profile/champions    one file per title (<season-id>.xml)
//   <root>/device/controls.cfg  keyboard bindings for this device
//   <root>/device/settings.cfg  language and device preferences
//   <root>/device/diagnostics   log.txt and invariant.json
//   <root>/export               exported club and diagnostics files (native)
int platform_get_profile_clubs_dir(char* result, size_t max_len);
int platform_get_profile_seasons_dir(char* result, size_t max_len);
int platform_get_profile_champions_dir(char* result, size_t max_len);
int platform_get_device_dir(char* result, size_t max_len);
int platform_get_controls_path(char* result, size_t max_len);
int platform_get_settings_path(char* result, size_t max_len);
int platform_get_resume_path(char* result, size_t max_len);
int platform_get_diagnostics_dir(char* result, size_t max_len);
int platform_get_diagnostics_log_path(char* result, size_t max_len);
int platform_get_invariant_dump_path(char* result, size_t max_len);
int platform_get_export_dir(char* result, size_t max_len);

// Lists sorted ".xml" filenames inside `dir_path` (excluding dotfiles and "teams.xml").
int platform_list_xml_files(const char* dir_path, char out_names[][256], int max_files);

// Lists all sorted non-dot ".xml" filenames inside `dir_path`.
int platform_list_dir_xml_files(const char* dir_path, char out_names[][256], int max_files);

// Returns the file's last-modification time as Unix epoch seconds, or 0 if unavailable.
long long platform_file_mtime(const char* path);

typedef enum { WRITE_COMPLETE, WRITE_PENDING, WRITE_FAILED } FileWriteStatus;

// A sibling file private to this running game, for replacing path in one step.
int platform_get_staging_path(char* result, size_t max_len, const char* path);

// Publish a closed file. For a staged replacement, the old file stays visible until commit.
// Pass path itself for an in-place edit, or NULL to delete path on commit.
FileWriteStatus platform_commit_file(const char* path, const char* source);
// Like platform_commit_file, but on asynchronous storage waits for prior commits to succeed
// before publishing `path` (dropping `source` if any prior commit fails).
FileWriteStatus platform_commit_after_pending(const char* path, const char* source);
FileWriteStatus platform_file_status(const char* path);

// A record is a file named by its identity: <dir>/<id>.xml. An identity can come from someone else's file, so one that
// could name anything but a plain file in `dir` is refused here, where names are made.
#define RECORD_ID_MAX 40
int platform_record_id_is_valid(const char* id);
int platform_record_path(char* out, size_t max_len, const char* dir, const char* id); // 0 on success

// Writes `record` to the file it is given; 0 on success.
typedef int (*RecordWriter)(const void* record, const char* filename);
// Write a record beside its place, creating `dir` if needed: `out_path` is where it belongs, `out_staged` where it now
// is. 0 on success; on failure nothing is left behind.
int platform_stage_record(
    char out_path[PATH_MAX], char out_staged[PATH_MAX], const char* dir, const char* id, RecordWriter write,
    const void* record
);
// Stage a record and commit it.
FileWriteStatus platform_write_record(const char* dir, const char* id, RecordWriter write, const void* record);

// Export a text/XML file for the player: writes <root>/export/<filename> atomically on native
// (copying the full path to `out_path`) or triggers a browser download on WebAssembly (copying
// `filename` to `out_path`). Returns 0 on success, -1 on failure.
int platform_export_file(const char* filename, const char* content, size_t len, char* out_path, size_t out_path_size);

// WebAssembly: opens a file picker for a club XML file (no-op on native, where Clubs Import reads
// files placed in <root>/export/). Returns 0 if a picker was opened, 1 if native scan should run.
int platform_request_import_club(void);
// Consumes the most recently picked browser club XML text into `out_buf`. Returns 1 if data arrived,
// -1 if the dialog was cancelled, or 0 if still pending / unsupported.
int platform_take_imported_club(char* out_buf, size_t max_len);

// Suspends the current thread for approximately `milliseconds` ms.
// No-op on WebAssembly (browser main thread must never block).
void platform_sleep_ms(unsigned int milliseconds);

#endif // PLATFORM_H
