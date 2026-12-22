#ifndef SERVMON_SOURCE_H
#define SERVMON_SOURCE_H

#include <stddef.h>
#include <stdint.h>

/* Source contract (Spec #1 / ADR-0001): a Source returns RAW cumulative
 * values only. All percentages are computed in the core, exactly once.
 * CPU category counters are unit-agnostic (only deltas are used).
 * Per-process cpu_time_ns is cumulative CPU time in nanoseconds, so the
 * core can divide a delta by the wall-clock Sample interval. */

typedef struct {
    uint64_t user, nice, system, idle;
    uint64_t iowait, irq, softirq, steal;
} CpuTicks;

typedef struct {
    uint64_t total_bytes;
    uint64_t available_bytes; /* total minus used (platform-defined used) */
} MemRaw;

typedef struct {
    uint64_t total_blocks, free_blocks, avail_blocks, block_size;
} DiskRaw;

typedef struct {
    int pid;
    char name[64];
    uint64_t cpu_time_ns;    /* cumulative user+system CPU time */
    uint64_t resident_bytes;
} ProcRaw;

typedef struct {
    int ok_cpu; CpuTicks cpu;
    int ok_mem; MemRaw mem;
    int ok_disk; DiskRaw disk;
    int procs_ok;
    ProcRaw *procs;          /* owned by caller after read; freed by release */
    size_t proc_count;
} RawSample;

typedef struct Source {
    const char *label;
    int (*read)(void *ctx, RawSample *out);   /* per-Metric ok_* flags in *out */
    void (*release)(void *ctx, RawSample *out);
    void *ctx;
} Source;

static inline int source_read(Source *s, RawSample *out) { return s->read(s->ctx, out); }
static inline void source_release(Source *s, RawSample *out) {
    if (s->release) s->release(s->ctx, out);
}

/* Implemented per platform (one is linked per build target). */
Source source_platform(void);

#endif
