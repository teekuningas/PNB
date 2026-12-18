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

// Ensures the application's save directory exists.
// ~/.pnb/saves/ on Linux
// %USERPROFILE%/AppData/Local/PNB/saves/ on Windows
// /saves on WebAssembly (Emscripten IDBFS / MEMFS)
// Returns 0 on success, 1 on failure.
int platform_ensure_save_dir(void);

// Constructs the full, platform-specific path for a given save slot.
// result: A buffer to write the path into.
// slot: The save slot number (0-4).
// Returns 0 on success, 1 on failure (e.g., path too long).
int platform_get_save_path(char* result, size_t max_len, int slot);

// Constructs the default user-writable debug log path (~/.pnb/debug.log on Linux,
// %USERPROFILE%\AppData\Local\PNB\debug.log on Windows). Returns 0 on success, 1 when
// unavailable (including WebAssembly, which logs to console instead of writing files).
int platform_get_debug_log_path(char* result, size_t max_len);

// Constructs the path of the Hall of Fame, every finished season's champions: ~/.pnb/hall_of_fame.xml on Linux,
// %USERPROFILE%/AppData/Local/PNB/hall_of_fame.xml on Windows, /saves/hall_of_fame.xml on WebAssembly.
// Returns 0 on success, 1 on failure.
int platform_get_hall_of_fame_path(char* result, size_t max_len);

// Constructs the full, platform-specific path for user custom team XML files.
// ~/.pnb/teams on Linux, %USERPROFILE%/AppData/Local/PNB/teams on Windows, /saves/teams on WebAssembly.
// Returns 0 on success, 1 on failure.
int platform_get_teams_dir(char* result, size_t max_len);

// Ensures the user custom teams directory exists. Returns 0 on success, 1 on failure.
int platform_ensure_teams_dir(void);

// Constructs the full, platform-specific path for user custom keyboard bindings.
// ~/.pnb/controls.cfg on Linux, %USERPROFILE%/AppData/Local/PNB/controls.cfg on Windows, /saves/controls.cfg on WASM.
// Returns 0 on success, 1 on failure.
int platform_get_controls_path(char* result, size_t max_len);

// Lists sorted ".xml" filenames inside `dir_path` (excluding dotfiles and "teams.xml").
// Returns the number of filenames written to `out_names` (0 if directory does not exist or is empty).
int platform_list_xml_files(const char* dir_path, char out_names[][256], int max_files);

typedef enum { WRITE_COMPLETE, WRITE_PENDING, WRITE_FAILED } FileWriteStatus;

// A sibling file private to this running game, for replacing path in one step.
int platform_get_staging_path(char* result, size_t max_len, const char* path);

// Publish a closed file. For a staged replacement, the old file stays visible until commit.
// Pass path itself for an in-place edit, or NULL to delete path on commit.
FileWriteStatus platform_commit_file(const char* path, const char* source);
FileWriteStatus platform_file_status(const char* path);

// Suspends the current thread for approximately `milliseconds` ms.
// No-op on WebAssembly (browser main thread must never block).
void platform_sleep_ms(unsigned int milliseconds);

#endif // PLATFORM_H
