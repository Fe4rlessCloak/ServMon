#ifndef SERVMON_CONFIG_H
#define SERVMON_CONFIG_H

typedef struct {
    double interval_sec;          /* default 2 */
    long summary_interval_sec;    /* default 3600 */
    double cpu_warn, cpu_crit;    /* defaults 80/90 */
    double mem_warn, mem_crit;    /* defaults 80/90 */
    double disk_warn, disk_crit;  /* defaults 85/95 */
    int top_n;                    /* default 5 */
    int once;
    long samples;                 /* 0 = run until interrupted */
    char log_dir[256];            /* default "logs" */
} Config;

void config_defaults(Config *cfg);
/* Returns 0 on success, 1 if help was requested, 2 on error (usage to stderr). */
int config_parse(Config *cfg, int argc, char **argv);
void config_usage(const char *prog);

#endif
