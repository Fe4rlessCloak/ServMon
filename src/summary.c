#include "summary.h"
#include <errno.h>
#include <string.h>
#include <sys/stat.h>

void summary_init(SummaryAgg *agg) { summary_reset(agg); }

void summary_reset(SummaryAgg *agg) {
    memset(agg, 0, sizeof *agg);
    agg->window_start = time(NULL);
}

static void add_one(MetricAgg *m, int has, double pct, double warn) {
    if (!has) return;
    m->sum += pct; m->count++;
    if (pct > m->peak) m->peak = pct;
    if (pct >= warn) m->over_warn++;
}

void summary_add(SummaryAgg *agg, const MetricValues *v, const Config *cfg) {
    add_one(&agg->cpu, v->has_cpu, v->cpu_pct, cfg->cpu_warn);
    add_one(&agg->mem, v->has_mem, v->mem_pct, cfg->mem_warn);
    add_one(&agg->disk, v->has_disk, v->disk_pct, cfg->disk_warn);
}

int summary_total_count(const SummaryAgg *agg) {
    return (int)(agg->cpu.count + agg->mem.count + agg->disk.count);
}

int summary_open(SummaryReport *rep, const char *log_dir) {
    rep->fp = NULL; rep->path[0] = '\0';
    if (mkdir(log_dir, 0755) != 0 && errno != EEXIST) return -1;
    char ts[32]; time_t now = time(NULL); struct tm tmv;
    if (!localtime_r(&now, &tmv)) return -1;
    strftime(ts, sizeof ts, "%Y%m%d-%H%M%S", &tmv);
    snprintf(rep->path, sizeof rep->path, "%s/servmon-summary-%s.txt", log_dir, ts);
    rep->fp = fopen(rep->path, "a");
    return rep->fp ? 0 : -1;
}

static void fmt_ts(char *buf, size_t n, time_t t) {
    struct tm tmv;
    if (!localtime_r(&t, &tmv)) { snprintf(buf, n, "?"); return; }
    strftime(buf, n, "%Y-%m-%d %H:%M:%S", &tmv);
}

static void metric_row(FILE *fp, const char *name, const MetricAgg *m) {
    if (m->count > 0)
        fprintf(fp, "%-8s avg=%5.1f%% peak=%5.1f%% samples=%ld over-warn=%.1f%%\n",
                name, m->sum / (double)m->count, m->peak, m->count,
                100.0 * (double)m->over_warn / (double)m->count);
    else
        fprintf(fp, "%-8s avg=   -- peak=   -- samples=0 over-warn=--\n", name);
}

void summary_flush(SummaryReport *rep, const SummaryAgg *agg, int partial) {
    if (!rep->fp) return;
    char a[32], b[32];
    fmt_ts(a, sizeof a, agg->window_start);
    fmt_ts(b, sizeof b, time(NULL));
    fprintf(rep->fp, "Summary report [%s to %s]%s\n", a, b,
            partial ? " (partial)" : "");
    metric_row(rep->fp, "CPU", &agg->cpu);
    metric_row(rep->fp, "Memory", &agg->mem);
    metric_row(rep->fp, "Disk", &agg->disk);
    fputc('\n', rep->fp);
    fflush(rep->fp);
}

void summary_close(SummaryReport *rep) {
    if (rep->fp) { fclose(rep->fp); rep->fp = NULL; }
}
