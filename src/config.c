#include "config.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void config_defaults(Config *cfg) {
    cfg->interval_sec = 2.0;
    cfg->summary_interval_sec = 3600;
    cfg->cpu_warn = 80; cfg->cpu_crit = 90;
    cfg->mem_warn = 80; cfg->mem_crit = 90;
    cfg->disk_warn = 85; cfg->disk_crit = 95;
    cfg->top_n = 5;
    cfg->once = 0;
    cfg->samples = 0;
    snprintf(cfg->log_dir, sizeof cfg->log_dir, "logs");
}

void config_usage(const char *prog) {
    fprintf(stderr,
        "Usage: %s [--once] [--samples N] [--interval SEC]\n"
        "           [--summary-interval SEC]\n"
        "           [--cpu-warn P] [--cpu-crit P] [--mem-warn P] [--mem-crit P]\n"
        "           [--disk-warn P] [--disk-crit P] [--top-n N]\n"
        "           [--log-dir DIR] [--help]\n", prog);
}

static int parse_double(const char *s, double *out) {
    char *end; double v = strtod(s, &end);
    if (end == s || *end != '\0') return -1;
    *out = v; return 0;
}
static int parse_long(const char *s, long *out) {
    char *end; long v = strtol(s, &end, 10);
    if (end == s || *end != '\0') return -1;
    *out = v; return 0;
}

static int threshold_pair(const char *name, double warn, double crit) {
    if (warn < 0 || warn > 100 || crit < 0 || crit > 100 || warn >= crit) {
        fprintf(stderr, "servmon: invalid thresholds for %s: warn=%.1f crit=%.1f "
                        "(need 0 <= warn < crit <= 100)\n", name, warn, crit);
        return -1;
    }
    return 0;
}

int config_parse(Config *cfg, int argc, char **argv) {
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        double d; long l;
        const char *val = NULL;
        int is_double = 0, is_long = 0;
        double *d_apply = NULL; long *l_apply = NULL;

        if (!strcmp(a, "--help") || !strcmp(a, "-h")) return 1;
        if (!strcmp(a, "--once")) { cfg->once = 1; continue; }

        if (!strcmp(a, "--interval")) { is_double = 1; d_apply = &cfg->interval_sec; }
        else if (!strcmp(a, "--cpu-warn")) { is_double = 1; d_apply = &cfg->cpu_warn; }
        else if (!strcmp(a, "--cpu-crit")) { is_double = 1; d_apply = &cfg->cpu_crit; }
        else if (!strcmp(a, "--mem-warn")) { is_double = 1; d_apply = &cfg->mem_warn; }
        else if (!strcmp(a, "--mem-crit")) { is_double = 1; d_apply = &cfg->mem_crit; }
        else if (!strcmp(a, "--disk-warn")) { is_double = 1; d_apply = &cfg->disk_warn; }
        else if (!strcmp(a, "--disk-crit")) { is_double = 1; d_apply = &cfg->disk_crit; }
        else if (!strcmp(a, "--summary-interval")) { is_long = 1; l_apply = &cfg->summary_interval_sec; }
        else if (!strcmp(a, "--samples")) { is_long = 1; l_apply = &cfg->samples; }
        else if (!strcmp(a, "--top-n")) { is_long = 1; if (i + 1 >= argc) { config_usage(argv[0]); return 2; } val = argv[++i]; if (parse_long(val, &l)) { fprintf(stderr, "servmon: bad value for %s: %s\n", a, val); config_usage(argv[0]); return 2; } cfg->top_n = (int)l; continue; }
        else if (!strcmp(a, "--log-dir")) { if (i + 1 >= argc) { config_usage(argv[0]); return 2; } snprintf(cfg->log_dir, sizeof cfg->log_dir, "%s", argv[++i]); continue; }
        else { fprintf(stderr, "servmon: unknown option: %s\n", a); config_usage(argv[0]); return 2; }

        if (i + 1 >= argc) { fprintf(stderr, "servmon: missing value for %s\n", a); config_usage(argv[0]); return 2; }
        val = argv[++i];
        if (is_double) {
            if (parse_double(val, &d)) { fprintf(stderr, "servmon: bad value for %s: %s\n", a, val); config_usage(argv[0]); return 2; }
            *d_apply = d;
        } else if (is_long) {
            if (parse_long(val, &l)) { fprintf(stderr, "servmon: bad value for %s: %s\n", a, val); config_usage(argv[0]); return 2; }
            *l_apply = l;
        }
    }
    if (cfg->interval_sec <= 0 || cfg->summary_interval_sec <= 0 ||
        cfg->samples < 0 || cfg->top_n <= 0) {
        fprintf(stderr, "servmon: intervals, --samples and --top-n must be positive "
                        "(--samples 0 means run until interrupted)\n");
        config_usage(argv[0]); return 2;
    }
    if (threshold_pair("cpu", cfg->cpu_warn, cfg->cpu_crit) ||
        threshold_pair("memory", cfg->mem_warn, cfg->mem_crit) ||
        threshold_pair("disk", cfg->disk_warn, cfg->disk_crit)) {
        config_usage(argv[0]); return 2;
    }
    return 0;
}
