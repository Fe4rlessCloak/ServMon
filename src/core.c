#include "core.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint64_t cpu_total(const CpuTicks *t) {
    return t->user + t->nice + t->system + t->idle +
           t->iowait + t->irq + t->softirq + t->steal;
}
static uint64_t cpu_busy(const CpuTicks *t) {
    return t->user + t->nice + t->system + t->irq + t->softirq + t->steal;
}

void core_init(CoreState *core) { memset(core, 0, sizeof *core); }

void core_release(CoreState *core) {
    free(core->prev_procs);
    core->prev_procs = NULL; core->prev_proc_count = 0; core->has_prev_procs = 0;
}

static int proc_cmp(const void *a, const void *b) {
    const ProcMetric *x = a, *y = b;
    if (x->has_cpu != y->has_cpu) return y->has_cpu - x->has_cpu;
    if (x->has_cpu && x->cpu_pct != y->cpu_pct)
        return x->cpu_pct < y->cpu_pct ? 1 : -1;
    if (x->resident_bytes != y->resident_bytes)
        return x->resident_bytes < y->resident_bytes ? 1 : -1;
    return x->pid - y->pid;
}

static void compute_procs(CoreState *core, const RawSample *raw,
                          int64_t mono_ns, MetricValues *out) {
    if (!raw->procs_ok) return;
    out->procs_available = 1;
    out->proc_count = raw->proc_count;
    if (raw->proc_count == 0) { out->procs = NULL; }
    else {
        out->procs = calloc(raw->proc_count, sizeof(ProcMetric));
        if (!out->procs) { out->proc_count = 0; return; }
    }
    int64_t elapsed = mono_ns - core->prev_proc_mono_ns;
    for (size_t i = 0; i < raw->proc_count; i++) {
        const ProcRaw *p = &raw->procs[i];
        ProcMetric *m = &out->procs[i];
        m->pid = p->pid;
        snprintf(m->name, sizeof m->name, "%s", p->name);
        m->resident_bytes = p->resident_bytes;
        if (raw->ok_mem && raw->mem.total_bytes > 0) {
            m->has_mem_pct = 1;
            m->mem_pct = 100.0 * (double)p->resident_bytes /
                         (double)raw->mem.total_bytes;
        }
        if (core->has_prev_procs && elapsed > 0) {
            for (size_t j = 0; j < core->prev_proc_count; j++) {
                if (core->prev_procs[j].pid == p->pid) {
                    uint64_t cur = p->cpu_time_ns, prev = core->prev_procs[j].cpu_time_ns;
                    if (cur >= prev) { /* smaller = pid reused: treat as new */
                        m->has_cpu = 1;
                        m->cpu_pct = 100.0 * (double)(cur - prev) / (double)elapsed;
                    }
                    break;
                }
            }
        }
    }
    if (out->proc_count > 1)
        qsort(out->procs, out->proc_count, sizeof(ProcMetric), proc_cmp);
    /* Remember this Sample's raw processes as the next predecessor. */
    free(core->prev_procs);
    core->prev_procs = NULL; core->prev_proc_count = raw->proc_count;
    if (raw->proc_count > 0) {
        core->prev_procs = malloc(raw->proc_count * sizeof(ProcRaw));
        if (core->prev_procs)
            memcpy(core->prev_procs, raw->procs, raw->proc_count * sizeof(ProcRaw));
        else core->prev_proc_count = 0;
    }
    core->has_prev_procs = 1;
    core->prev_proc_mono_ns = mono_ns;
}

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
        uint64_t avail = raw->mem.available_bytes;
        uint64_t used = avail <= raw->mem.total_bytes
                        ? raw->mem.total_bytes - avail : 0;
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
    compute_procs(core, raw, mono_ns, out);
    core->prev_mono_ns = mono_ns;
}
