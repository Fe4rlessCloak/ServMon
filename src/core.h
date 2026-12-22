#ifndef SERVMON_CORE_H
#define SERVMON_CORE_H

#include <stddef.h>
#include <stdint.h>
#include "source.h"

/* One process in the top-processes table, core-computed for a Sample.
 * Sorted: measured CPU % descending first, then resident size;
 * first-seen processes (has_cpu=0, displayed "--") rank last. */
typedef struct {
    int pid;
    char name[64];
    int has_cpu; double cpu_pct;       /* delta cpu_time / wall interval */
    int has_mem_pct; double mem_pct;   /* resident / total memory */
    uint64_t resident_bytes;
} ProcMetric;

/* Core-owned Metric percentages for one Sample.
 * has_* is false when the Metric is unavailable or has no predecessor
 * Sample to delta against; such Metrics display as "--".
 * procs[] is malloc'd by core_compute (caller frees); proc_count==0 and
 * procs_available==0 when the Source returned no process list. */
typedef struct {
    int has_cpu; double cpu_pct;
    int has_mem; double mem_pct;
    int has_disk; double disk_pct;
    ProcMetric *procs;
    size_t proc_count;
    int procs_available;
} MetricValues;

typedef struct {
    int has_prev_cpu;
    CpuTicks prev_cpu;
    int64_t prev_mono_ns;
    ProcRaw *prev_procs;
    size_t prev_proc_count;
    int has_prev_procs;
    int64_t prev_proc_mono_ns;
} CoreState;

void core_init(CoreState *core);
void core_release(CoreState *core); /* frees stored predecessor processes */
void core_compute(CoreState *core, const RawSample *raw, int64_t mono_ns,
                  MetricValues *out);

#endif
