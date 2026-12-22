#include "render.h"
#include <time.h>
#include <unistd.h>

static void metric_line(FILE *out, const char *label, int has, double pct,
                        AlertState st, int color) {
    const char *code = NULL;
    if (color && st == ALERT_WARN) code = "\033[33m";
    else if (color && st == ALERT_CRIT) code = "\033[31m";
    if (code) fputs(code, out);
    if (has) fprintf(out, "%-8s : %5.1f%% [%s]\n", label, pct, alert_level_name(st));
    else fprintf(out, "%-8s :    -- [%s]\n", label, alert_level_name(st));
    if (code) fputs("\033[0m", out);
}

static void proc_table(FILE *out, const MetricValues *v, int top_n) {
    fprintf(out, "Top processes:\n");
    if (!v->procs_available) { fprintf(out, "  (unavailable)\n"); return; }
    if (v->proc_count == 0) { fprintf(out, "  (none)\n"); return; }
    size_t show = v->proc_count;
    if (top_n > 0 && (size_t)top_n < show) show = (size_t)top_n;
    for (size_t i = 0; i < show; i++) {
        const ProcMetric *m = &v->procs[i];
        char cpu[16], mem[16];
        if (m->has_cpu) snprintf(cpu, sizeof cpu, "%5.1f%%", m->cpu_pct);
        else snprintf(cpu, sizeof cpu, "   --");
        if (m->has_mem_pct) snprintf(mem, sizeof mem, "%5.1f%%", m->mem_pct);
        else snprintf(mem, sizeof mem, "   --");
        fprintf(out, "%6d %-24.24s %s %s\n", m->pid, m->name, cpu, mem);
    }
}

void render_sample(FILE *out, const char *source_label,
                   const MetricValues *v, const AlertStates *st,
                   const char *last_alert, int color,
                   long next_summary_in_sec, int top_n, int show_quit_hint) {
    char host[128] = "?"; char tbuf[32] = "?";
    time_t now = time(NULL); struct tm tmv;
    if (gethostname(host, sizeof host) != 0) host[0] = '\0';
    if (localtime_r(&now, &tmv)) strftime(tbuf, sizeof tbuf, "%Y-%m-%d %H:%M:%S", &tmv);
    fprintf(out, "ServMon -- Source: %s\n", source_label);
    fprintf(out, "Host: %s  Time: %s", host, tbuf);
    if (next_summary_in_sec >= 0)
        fprintf(out, "  Next summary in: %lds", next_summary_in_sec);
    fputc('\n', out);
    metric_line(out, "CPU", v->has_cpu, v->cpu_pct, st->cpu, color);
    metric_line(out, "Memory", v->has_mem, v->mem_pct, st->mem, color);
    metric_line(out, "Disk", v->has_disk, v->disk_pct, st->disk, color);
    proc_table(out, v, top_n);
    if (last_alert && last_alert[0])
        fprintf(out, "Last Alert: %s\n", last_alert);
    if (show_quit_hint)
        fprintf(out, "Press Ctrl-C to quit.\n");
}
