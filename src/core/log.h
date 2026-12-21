#ifndef PNB_LOG_H
#define PNB_LOG_H

// Unified diagnostics logger and black-box report builder.
//
// Keeps a bounded in-memory ring of the latest log lines, echoes to stdout/stderr, and
// persists to device/diagnostics/log.txt on WARN/ERROR and shutdown. `diagnostics_build_report`
// formats a self-contained, profile-free text report for troubleshooting (version, platform,
// surface, device settings, active inputs, log ring, and any invariant dump).

#include <stddef.h>
#include "i18n.h"
#include "input_router.h"
#include "key_config.h"
#include "screen.h"

#define PNB_LOG_RING_CAPACITY 256
#define PNB_LOG_LINE_MAX 256

typedef enum {
    LOG_INFO = 0,
    LOG_WARN = 1,
    LOG_ERROR = 2,
} LogLevel;

typedef struct {
    const char* version;
    const char* platform;
    ScreenSurface surface;
    int sound_enabled;
    Language language;
    const InputRouter* router;
    const KeyBindings* bindings;
    const char* invariant_path; // optional path to device/diagnostics/invariant.json
} DiagnosticsSnapshot;

// Name the file the log is kept in (NULL for none, as in tests). Lines logged before it was known stay, and are written
// with the first flush.
void pnb_log_open(const char* log_file_path);

// Record a log line at `level`, echo it to stdout/stderr, and flush on WARN/ERROR.
#if defined(__GNUC__) || defined(__clang__)
void pnb_log(LogLevel level, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
#else
void pnb_log(LogLevel level, const char* fmt, ...);
#endif

// Atomically flush the current ring buffer to the bound log file path (no-op if unbound).
void pnb_log_flush(void);

// Number of lines currently stored in the ring (0..PNB_LOG_RING_CAPACITY).
int pnb_log_line_count(void);

// Build a profile-free diagnostics report into `out`. Returns bytes written (excluding NUL).
size_t diagnostics_build_report(const DiagnosticsSnapshot* snap, char* out, size_t max_len);

// Static platform label ("Linux", "Windows", or "WebAssembly").
const char* pnb_platform_name(void);

#endif /* PNB_LOG_H */
