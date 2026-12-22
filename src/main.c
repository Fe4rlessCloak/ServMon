#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <signal.h>
#include <unistd.h>
#include "config.h"
#include "core.h"
#include "source.h"
#include "render.h"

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
    int pr = config_parse(&cfg, argc, argv);
    if (pr == 1) { config_usage(argv[0]); return 0; }
    if (pr == 2) return 2;

    struct sigaction sa; memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_signal; sa.sa_flags = 0;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    Source src = source_platform();
    CoreState core; core_init(&core);
    int tty = isatty(STDOUT_FILENO);
    long limit = cfg.once ? 1 : cfg.samples; /* 0 = until interrupted */
    long count = 0;

    while (!stop_requested) {
        RawSample raw; MetricValues v;
        memset(&v, 0, sizeof v);
        if (source_read(&src, &raw) == 0) {
            core_compute(&core, &raw, monotonic_ns(), &v);
            source_release(&src, &raw);
        } /* else: every Metric displays -- this Sample; loop continues */
        if (tty && !cfg.once) fputs("\033[H\033[2J", stdout); /* redraw in place */
        render_sample_plain(stdout, src.label, &v);
        fflush(stdout);
        count++;
        if (limit > 0 && count >= limit) break;
        if (cfg.once) break;
        sleep_interval(cfg.interval_sec);
    }
    return 0;
}
