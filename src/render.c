#include "render.h"
#include <time.h>
#include <unistd.h>

static void fmt_metric(char *buf, size_t n, int has, double pct) {
    if (has) snprintf(buf, n, "%5.1f%%", pct);
    else snprintf(buf, n, "   --");
}

void render_sample_plain(FILE *out, const char *source_label,
                         const MetricValues *v) {
    char host[128] = "?"; char tbuf[32] = "?";
    char cpu[16], mem[16], disk[16];
    time_t now = time(NULL);
    struct tm tmv;
    if (gethostname(host, sizeof host) != 0) host[0] = '\0';
    if (localtime_r(&now, &tmv)) strftime(tbuf, sizeof tbuf, "%Y-%m-%d %H:%M:%S", &tmv);
    fmt_metric(cpu, sizeof cpu, v->has_cpu, v->cpu_pct);
    fmt_metric(mem, sizeof mem, v->has_mem, v->mem_pct);
    fmt_metric(disk, sizeof disk, v->has_disk, v->disk_pct);
    fprintf(out, "ServMon -- Source: %s\n", source_label);
    fprintf(out, "Host: %s  Time: %s\n", host, tbuf);
    fprintf(out, "CPU    : %s\n", cpu);
    fprintf(out, "Memory : %s\n", mem);
    fprintf(out, "Disk   : %s\n", disk);
}
