#include "core.h"
#include <string.h>

static uint64_t cpu_total(const CpuTicks *t) {
    return t->user + t->nice + t->system + t->idle +
           t->iowait + t->irq + t->softirq + t->steal;
}
static uint64_t cpu_busy(const CpuTicks *t) {
    return t->user + t->nice + t->system + t->irq + t->softirq + t->steal;
}

void core_init(CoreState *core) { memset(core, 0, sizeof *core); }

void core_compute(CoreState *core, const RawSample *raw, int64_t mono_ns,
                  MetricValues *out) {
    memset(out, 0, sizeof *out);

    if (raw->ok_cpu) {
        if (core->has_prev_cpu) {
            uint64_t d_total = cpu_total(&raw->cpu) - cpu_total(&core->prev_cpu);
            uint64_t d_busy = cpu_busy(&raw->cpu) - cpu_busy(&core->prev_cpu);
            if (d_total > 0) {
                out->has_cpu = 1;
                out->cpu_pct = 100.0 * (double)d_busy / (double)d_total;
            }
        }
        core->prev_cpu = raw->cpu;
        core->has_prev_cpu = 1;
    }
    if (raw->ok_mem && raw->mem.total_bytes > 0) {
        uint64_t used = raw->mem.total_bytes - raw->mem.available_bytes;
        if (raw->mem.available_bytes > raw->mem.total_bytes) used = 0;
        out->has_mem = 1;
        out->mem_pct = 100.0 * (double)used / (double)raw->mem.total_bytes;
    }
    if (raw->ok_disk) {
        uint64_t used = raw->disk.total_blocks - raw->disk.free_blocks;
        uint64_t denom = used + raw->disk.avail_blocks;
        if (denom > 0 && raw->disk.free_blocks <= raw->disk.total_blocks) {
            out->has_disk = 1;
            out->disk_pct = 100.0 * (double)used / (double)denom;
        }
    }
    core->prev_mono_ns = mono_ns;
}
