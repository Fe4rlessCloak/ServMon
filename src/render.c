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

void render_sample(FILE *out, const char *source_label,
                   const MetricValues *v, const AlertStates *st,
                   const char *last_alert, int color,
                   long next_summary_in_sec) {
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
    if (last_alert && last_alert[0])
        fprintf(out, "Last Alert: %s\n", last_alert);
}
