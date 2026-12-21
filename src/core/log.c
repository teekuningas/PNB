#include "log.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "gamepad.h"
#include "platform.h"

static char g_ring[PNB_LOG_RING_CAPACITY][PNB_LOG_LINE_MAX];
static int g_head = 0;
static int g_count = 0;
static unsigned int g_seq = 0;
static char g_log_path[PATH_MAX] = {0};

const char* pnb_platform_name(void)
{
#ifdef __EMSCRIPTEN__
    return "WebAssembly";
#elif defined(_WIN32)
    return "Windows";
#else
    return "Linux";
#endif
}

static const char* level_tag(LogLevel level)
{
    switch (level) {
    case LOG_WARN:
        return "WARN";
    case LOG_ERROR:
        return "ERROR";
    case LOG_INFO:
    default:
        return "INFO";
    }
}

void pnb_log_init(const char* log_file_path)
{
    memset(g_ring, 0, sizeof(g_ring));
    g_head = 0;
    g_count = 0;
    g_seq = 0;
    if (log_file_path && log_file_path[0] != '\0') {
        snprintf(g_log_path, sizeof(g_log_path), "%s", log_file_path);
    } else {
        g_log_path[0] = '\0';
    }
}

int pnb_log_line_count(void)
{
    return g_count;
}

static size_t format_ring(char* out, size_t max_len)
{
    if (!out || max_len == 0u) return 0u;
    size_t pos = 0u;
    out[0] = '\0';
    const int start = (g_count < PNB_LOG_RING_CAPACITY) ? 0 : g_head;
    for (int i = 0; i < g_count; i++) {
        const int idx = (start + i) % PNB_LOG_RING_CAPACITY;
        const size_t len = strlen(g_ring[idx]);
        if (pos + len + 2u >= max_len) break;
        memcpy(out + pos, g_ring[idx], len);
        pos += len;
        out[pos++] = '\n';
        out[pos] = '\0';
    }
    return pos;
}

void pnb_log_flush(void)
{
    if (g_log_path[0] == '\0' || g_count <= 0) return;

    char staged[PATH_MAX];
    if (platform_get_staging_path(staged, sizeof(staged), g_log_path) != 0) return;

    FILE* fp = fopen(staged, "w");
    if (!fp) return;

    const int start = (g_count < PNB_LOG_RING_CAPACITY) ? 0 : g_head;
    for (int i = 0; i < g_count; i++) {
        const int idx = (start + i) % PNB_LOG_RING_CAPACITY;
        fputs(g_ring[idx], fp);
        fputc('\n', fp);
    }

    int bad = ferror(fp);
    if (fclose(fp) != 0 || bad) {
        remove(staged);
        return;
    }
    platform_commit_file(g_log_path, staged);
}

void pnb_log(LogLevel level, const char* fmt, ...)
{
    if (!fmt) return;

    char msg[224];
    va_list args;
    va_start(args, fmt);
    vsnprintf(msg, sizeof(msg), fmt, args);
    va_end(args);

    size_t len = strlen(msg);
    while (len > 0u && (msg[len - 1u] == '\n' || msg[len - 1u] == '\r')) {
        msg[--len] = '\0';
    }

    g_seq++;
    snprintf(g_ring[g_head], sizeof(g_ring[g_head]), "[%04u %s] %s", g_seq, level_tag(level), msg);
    const char* line = g_ring[g_head];

    g_head = (g_head + 1) % PNB_LOG_RING_CAPACITY;
    if (g_count < PNB_LOG_RING_CAPACITY) g_count++;

    FILE* stream = (level == LOG_INFO) ? stdout : stderr;
    fprintf(stream, "%s\n", line);

    if (level >= LOG_WARN && g_log_path[0] != '\0') {
        pnb_log_flush();
    }
}

static void append_fmt(char* out, size_t max_len, size_t* pos, const char* fmt, ...)
{
    if (!out || !pos || *pos + 1u >= max_len) return;
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(out + *pos, max_len - *pos, fmt, args);
    va_end(args);
    if (n > 0) {
        size_t added = (size_t)n;
        if (*pos + added >= max_len) {
            *pos = max_len - 1u;
        } else {
            *pos += added;
        }
    }
}

size_t diagnostics_build_report(const DiagnosticsSnapshot* snap, char* out, size_t max_len)
{
    if (!out || max_len == 0u) return 0u;
    size_t pos = 0u;
    out[0] = '\0';

    const char* version = (snap && snap->version) ? snap->version : "unknown";
    const char* platform = (snap && snap->platform) ? snap->platform : pnb_platform_name();
    append_fmt(out, max_len, &pos, "PNB Diagnostics Report\n");
    append_fmt(out, max_len, &pos, "version: %s (%s)\n", version, platform);

    if (snap) {
        append_fmt(
            out, max_len, &pos, "surface: %dx%d px (px_per_reference=%.2f)\n", snap->surface.width_px,
            snap->surface.height_px, (double)snap->surface.px_per_reference
        );
        append_fmt(out, max_len, &pos, "audio: %s\n", snap->sound_enabled ? "enabled" : "disabled");
        append_fmt(out, max_len, &pos, "language: %s\n", snap->language == LANG_EN ? "en" : "fi");

        if (snap->router) {
            int kb =
                (snap->router->present[INPUT_SRC_KEYBOARD_1] || snap->router->present[INPUT_SRC_KEYBOARD_2]) ? 1 : 0;
            int touch = snap->router->present[INPUT_SRC_TOUCH] ? 1 : 0;
            int pads = 0;
            for (int i = 0; i < GAMEPAD_MAX_SLOTS; i++) {
                if (snap->router->present[INPUT_SRC_GAMEPAD_0 + i]) pads++;
            }
            append_fmt(out, max_len, &pos, "inputs: keyboard=%d touch=%d gamepads=%d\n", kb, touch, pads);
        }
        if (snap->bindings) {
            char p1_dirs[64], p2_dirs[64];
            key_config_format_directions(&snap->bindings->pads[0], LANG_EN, 1, p1_dirs, sizeof(p1_dirs));
            key_config_format_directions(&snap->bindings->pads[1], LANG_EN, 1, p2_dirs, sizeof(p2_dirs));
            append_fmt(
                out, max_len, &pos, "controls: P1=(%s, %s, %s) P2=(%s, %s, %s) pause=%s\n", p1_dirs,
                key_config_key_label(snap->bindings->pads[0].action, LANG_EN),
                key_config_key_label(snap->bindings->pads[0].second_action, LANG_EN), p2_dirs,
                key_config_key_label(snap->bindings->pads[1].action, LANG_EN),
                key_config_key_label(snap->bindings->pads[1].second_action, LANG_EN),
                key_config_key_label(snap->bindings->pause, LANG_EN)
            );
        }
    }

    append_fmt(out, max_len, &pos, "\n--- Log (%d lines) ---\n", g_count);
    if (pos + 1u < max_len) {
        pos += format_ring(out + pos, max_len - pos);
    }

    append_fmt(out, max_len, &pos, "\n--- Invariant Dump ---\n");
    int wrote_inv = 0;
    if (snap && snap->invariant_path && snap->invariant_path[0] != '\0') {
        FILE* fp = fopen(snap->invariant_path, "rb");
        if (fp) {
            const size_t cap = (max_len - pos > 32768u) ? 32768u : (max_len - pos - 1u);
            if (cap > 0u) {
                size_t n = fread(out + pos, 1, cap, fp);
                pos += n;
                out[pos] = '\0';
                wrote_inv = (n > 0u);
            }
            fclose(fp);
        }
    }
    if (!wrote_inv) {
        append_fmt(out, max_len, &pos, "none\n");
    }

    return pos;
}
