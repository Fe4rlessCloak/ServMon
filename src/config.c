#include "config.h"
#include <errno.h>
#include <math.h>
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

/* NaN/inf parse cleanly with strtod but would slip past every range
 * comparison (all NaN comparisons are false) — reject non-finite. */
static int parse_double(const char *s, double *out) {
    char *end; errno = 0; double v = strtod(s, &end);
    if (end == s || *end != '\0' || errno == ERANGE || !isfinite(v)) return -1;
    *out = v; return 0;
}
static int parse_long(const char *s, long *out) {
    char *end; errno = 0; long v = strtol(s, &end, 10);
    if (end == s || *end != '\0' || errno == ERANGE) return -1;
    *out = v; return 0;
}

static int threshold_pair(const char *name, double warn, double crit) {
    if (!isfinite(warn) || !isfinite(crit) ||
        warn < 0 || warn > 100 || crit < 0 || crit > 100 || warn >= crit) {
        fprintf(stderr, "servmon: invalid thresholds for %s: warn=%.1f crit=%.1f "
                        "(need 0 <= warn < crit <= 100)\n", name, warn, crit);
        return -1;
    }
    return 0;
}

typedef enum { OPT_DOUBLE, OPT_LONG, OPT_INT, OPT_STRING } OptKind;
typedef struct { const char *name; OptKind kind; void *dest; size_t cap; } OptSpec;

int config_parse(Config *cfg, int argc, char **argv) {
    const OptSpec specs[] = {
        { "--interval",         OPT_DOUBLE, &cfg->interval_sec,         0 },
        { "--cpu-warn",         OPT_DOUBLE, &cfg->cpu_warn,             0 },
        { "--cpu-crit",         OPT_DOUBLE, &cfg->cpu_crit,             0 },
        { "--mem-warn",         OPT_DOUBLE, &cfg->mem_warn,             0 },
        { "--mem-crit",         OPT_DOUBLE, &cfg->mem_crit,             0 },
        { "--disk-warn",        OPT_DOUBLE, &cfg->disk_warn,            0 },
        { "--disk-crit",        OPT_DOUBLE, &cfg->disk_crit,            0 },
        { "--summary-interval", OPT_LONG,   &cfg->summary_interval_sec, 0 },
        { "--samples",          OPT_LONG,   &cfg->samples,              0 },
        { "--top-n",            OPT_INT,    &cfg->top_n,                0 },
        { "--log-dir",          OPT_STRING, cfg->log_dir,               sizeof cfg->log_dir },
    };
    const size_t n_specs = sizeof specs / sizeof specs[0];

    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "--help")) return 1;
        if (!strcmp(a, "--once")) { cfg->once = 1; continue; }
        const OptSpec *spec = NULL;
        for (size_t s = 0; s < n_specs; s++)
            if (!strcmp(a, specs[s].name)) { spec = &specs[s]; break; }
        if (!spec) {
            fprintf(stderr, "servmon: unknown option: %s\n", a);
            config_usage(argv[0]); return 2;
        }
        if (i + 1 >= argc) {
            fprintf(stderr, "servmon: missing value for %s\n", a);
            config_usage(argv[0]); return 2;
        }
        const char *val = argv[++i];
        int ok;
        switch (spec->kind) {
            case OPT_DOUBLE: ok = parse_double(val, spec->dest) == 0; break;
            case OPT_LONG:   ok = parse_long(val, spec->dest) == 0; break;
            case OPT_INT: { long l; ok = parse_long(val, &l) == 0; if (ok) *(int *)spec->dest = (int)l; break; }
            case OPT_STRING: snprintf(spec->dest, spec->cap, "%s", val); ok = 1; break;
            default: ok = 0; break;
        }
        if (!ok) {
            fprintf(stderr, "servmon: bad value for %s: %s\n", a, val);
            config_usage(argv[0]); return 2;
        }
    }
    if (!isfinite(cfg->interval_sec) || cfg->interval_sec <= 0 ||
        cfg->summary_interval_sec <= 0 || cfg->samples < 0 || cfg->top_n <= 0) {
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
