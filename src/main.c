#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <signal.h>
#include <unistd.h>
#include "alert.h"
#include "config.h"
#include "core.h"
#include "eventlog.h"
#include "source.h"
#include "render.h"
#include "summary.h"

static volatile sig_atomic_t stop_requested = 0;
static void on_signal(int sig) { (void)sig; stop_requested = 1; }

static int64_t monotonic_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

static void sleep_interval(double sec) {
    struct timespec ts;
    ts.tv_sec = (time_t)sec;
    ts.tv_nsec = (long)((sec - (double)ts.tv_sec) * 1e9);
    nanosleep(&ts, NULL); /* interrupted early on signal (no SA_RESTART) */
}

int main(int argc, char **argv) {
    Config cfg; config_defaults(&cfg);
    int parse_result = config_parse(&cfg, argc, argv);
    if (parse_result == 1) { config_usage(argv[0]); return 0; }
    if (parse_result == 2) return 2;

    struct sigaction sa; memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_signal; sa.sa_flags = 0;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    /* Losing Alerts silently is unacceptable: unopenable log is fatal. */
    EventLog event_log;
    if (eventlog_open(&event_log, cfg.log_dir) != 0) {
        fprintf(stderr, "servmon: cannot open event log in '%s'\n", cfg.log_dir);
        return 1;
    }
    /* Summary failure is not fatal (only the event log is, per spec):
     * warn and run without Summary reports. */
    SummaryReport summary_file; int have_summary = 0;
    if (!cfg.once) {
        if (summary_open(&summary_file, cfg.log_dir) != 0) {
            fprintf(stderr, "servmon: warning: cannot open summary file in "
                            "'%s'; continuing without Summary reports\n", cfg.log_dir);
        } else have_summary = 1;
    }

    Source src = source_platform();
    CoreState core; core_init(&core);
    AlertStates alerts; alert_states_init(&alerts);
    SummaryAgg agg; summary_init(&agg);
    int tty = isatty(STDOUT_FILENO);
    long limit = cfg.once ? 1 : cfg.samples; /* 0 = until interrupted */
    long count = 0;
    char last_alert[128] = "";
    int64_t window_ns = (int64_t)cfg.summary_interval_sec * 1000000000LL;
    int64_t next_deadline = monotonic_ns() + window_ns;

    while (!stop_requested) {
        RawSample raw; MetricValues metrics;
        int64_t now_ns = monotonic_ns();
        memset(&metrics, 0, sizeof metrics);
        if (source_read(&src, &raw) == 0) {
            core_compute(&core, &raw, now_ns, &metrics);
            source_release(&src, &raw);
        } /* else: every Metric displays -- this Sample; loop continues */
        AlertEvent ev[3];
        int n = alert_update(&alerts, &metrics, &cfg, ev, 3);
        for (int i = 0; i < n; i++) {
            eventlog_write(&event_log, &ev[i]);
            eventlog_format(&ev[i], last_alert, sizeof last_alert);
        }
        if (have_summary) summary_add(&agg, &metrics, &cfg);
        if (tty && !cfg.once) fputs("\033[H\033[2J", stdout); /* redraw in place */
        long remain = -1;
        if (have_summary) {
            remain = (long)((next_deadline - now_ns + 999999999LL) / 1000000000LL);
            if (remain < 0) remain = 0;
        }
        /* --once is always plain; loop colour only on a TTY. */
        render_sample(stdout, src.label, &metrics, &alerts, last_alert,
                      tty && !cfg.once, remain, cfg.top_n, !cfg.once);
        free(metrics.procs);
        fflush(stdout);
        count++;
        if (have_summary && now_ns >= next_deadline) {
            summary_flush(&summary_file, &agg, 0);
            printf("Summary report written to %s\n", summary_file.path);
            fflush(stdout);
            summary_reset(&agg);
            next_deadline = now_ns + window_ns;
        }
        if (limit > 0 && count >= limit) break;
        if (cfg.once) break;
        sleep_interval(cfg.interval_sec);
    }
    /* Early end (signal or --samples finish): partial-window report. */
    if (have_summary && summary_total_count(&agg) > 0) {
        summary_flush(&summary_file, &agg, 1);
        printf("Summary report written to %s\n", summary_file.path);
    }
    core_release(&core);
    if (have_summary) summary_close(&summary_file);
    eventlog_close(&event_log);
    return 0;
}
