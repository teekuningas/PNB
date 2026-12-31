#ifndef TOOLS_BALANCE_PARALLEL_H
#define TOOLS_BALANCE_PARALLEL_H

/*
    parallel.h — fork()-based multi-core job runner for headless balance tools.

    Splits N independent jobs [0..count) across up to `workers` child processes, each writing fixed-size
    results (and optional variable-length text/log bytes) into anonymous tmpfile()s. The parent waits for
    every worker and reassembles both in exact job order, so output is deterministic for any worker count.
*/

#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

#define BALANCE_MAX_WORKERS 64

static inline int balance_default_workers(void)
{
    const long cores = sysconf(_SC_NPROCESSORS_ONLN);
    if (cores < 1) return 1;
    return (cores > BALANCE_MAX_WORKERS) ? BALANCE_MAX_WORKERS : (int)cores;
}

typedef int (*BalanceJobFn)(int job_index, void* out_item, FILE* log_out, void* ctx);

static inline void balance_copy_stream(FILE* src, FILE* dst)
{
    char buf[8192];
    rewind(src);
    for (;;) {
        const size_t n = fread(buf, 1, sizeof(buf), src);
        if (n == 0) break;
        fwrite(buf, 1, n, dst);
    }
}

/* Run `count` jobs across `workers` processes, storing `count` items of `item_size` bytes into `out_items`
 * and concatenating optional per-job output into `log_out` (may be NULL) in exact job order.
 * Returns 1 if every worker exited cleanly (job callback returned 0), 0 on any failure. */
static inline int balance_run_parallel(
    int count, int workers, size_t item_size, void* out_items, FILE* log_out, BalanceJobFn fn, void* ctx
)
{
    if (count <= 0) return 1;
    if (workers < 1) workers = 1;
    if (workers > BALANCE_MAX_WORKERS) workers = BALANCE_MAX_WORKERS;
    if (workers > count) workers = count;

    if (workers == 1) {
        char* dst = (char*)out_items;
        for (int i = 0; i < count; i++) {
            if (fn(i, dst + (size_t)i * item_size, log_out, ctx) != 0) return 0;
        }
        return 1;
    }

    FILE* files[BALANCE_MAX_WORKERS];
    FILE* logs[BALANCE_MAX_WORKERS];
    pid_t pids[BALANCE_MAX_WORKERS];
    int starts[BALANCE_MAX_WORKERS];
    int lens[BALANCE_MAX_WORKERS];

    fflush(NULL);
    const int base = count / workers;
    const int extra = count % workers;
    int offset = 0;

    for (int w = 0; w < workers; w++) {
        starts[w] = offset;
        lens[w] = base + (w < extra ? 1 : 0);
        offset += lens[w];
        files[w] = tmpfile();
        logs[w] = log_out ? tmpfile() : NULL;
        if (!files[w] || (log_out && !logs[w])) return 0;
        pids[w] = fork();
        if (pids[w] < 0) return 0;
        if (pids[w] == 0) {
            void* buf = malloc(item_size);
            if (!buf) _exit(1);
            int failed = 0;
            for (int i = 0; i < lens[w]; i++) {
                if (fn(starts[w] + i, buf, logs[w], ctx) != 0) {
                    failed = 1;
                    break;
                }
                if (fwrite(buf, item_size, 1, files[w]) != 1) {
                    failed = 1;
                    break;
                }
            }
            free(buf);
            if (fflush(files[w]) != 0 || (logs[w] && fflush(logs[w]) != 0)) failed = 1;
            _exit(failed ? 1 : 0);
        }
    }

    int ok = 1;
    char* dst = (char*)out_items;
    for (int w = 0; w < workers; w++) {
        int status = 0;
        waitpid(pids[w], &status, 0);
        if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) ok = 0;
        rewind(files[w]);
        if (ok) {
            const size_t got = fread(dst + (size_t)starts[w] * item_size, item_size, (size_t)lens[w], files[w]);
            if (got != (size_t)lens[w]) ok = 0;
            if (log_out && logs[w]) balance_copy_stream(logs[w], log_out);
        }
        fclose(files[w]);
        if (logs[w]) fclose(logs[w]);
    }
    return ok;
}

#endif /* TOOLS_BALANCE_PARALLEL_H */
