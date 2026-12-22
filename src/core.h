#ifndef SERVMON_CORE_H
#define SERVMON_CORE_H

#include <stdint.h>
#include "source.h"

/* Core-owned Metric percentages for one Sample.
 * has_* is false when the Metric is unavailable or has no predecessor
 * Sample to delta against; such Metrics display as "--". */
typedef struct {
    int has_cpu; double cpu_pct;
    int has_mem; double mem_pct;
    int has_disk; double disk_pct;
} MetricValues;

typedef struct {
    int has_prev_cpu;
    CpuTicks prev_cpu;
    int64_t prev_mono_ns;
} CoreState;

void core_init(CoreState *core);
void core_compute(CoreState *core, const RawSample *raw, int64_t mono_ns,
                  MetricValues *out);

#endif
