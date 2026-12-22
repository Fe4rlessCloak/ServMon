/* Fake-Source tests at the Source seam (Spec #1, ticket #3).
 * Scripted raw readings in, computed Metric percentages out. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <unistd.h>
#include "../src/source.h"
#include "../src/core.h"
#include "../src/alert.h"
#include "../src/eventlog.h"
#include "../src/config.h"
#include "../src/summary.h"

static int failures = 0, checks = 0;
#define CHECK(cond, msg) do { checks++; if (!(cond)) { failures++; \
    printf("FAIL: %s (%s:%d)\n", msg, __FILE__, __LINE__); } } while (0)
#define CLOSE(a, b) (fabs((a) - (b)) < 0.001)

typedef struct { RawSample samples[4]; int n, idx; } FakeCtx;

static int fake_read(void *ctx, RawSample *out) {
    FakeCtx *f = ctx;
    if (f->idx >= f->n) return -1;
    *out = f->samples[f->idx++];
    if (out->proc_count) {
        out->procs = malloc(out->proc_count * sizeof(ProcRaw));
        memcpy(out->procs, f->samples[f->idx - 1].procs,
               out->proc_count * sizeof(ProcRaw));
    }
    return 0;
}
static void fake_release(void *ctx, RawSample *out) {
    (void)ctx; free(out->procs); out->procs = NULL; out->proc_count = 0;
}

static RawSample base_sample(void) {
    RawSample s; memset(&s, 0, sizeof s);
    s.ok_cpu = 1; s.ok_mem = 1; s.ok_disk = 1; s.procs_ok = 1;
    s.mem.total_bytes = 1000; s.mem.available_bytes = 250;          /* 75.0% */
    s.disk.total_blocks = 1000; s.disk.free_blocks = 200;
    s.disk.avail_blocks = 700; s.disk.block_size = 1;               /* 800/1500 */
    s.cpu.user = 100; s.cpu.system = 50; s.cpu.idle = 850;           /* busy 150/1000 */
    return s;
}

int main(void) {
    FakeCtx fake; memset(&fake, 0, sizeof fake);
    fake.samples[0] = base_sample();
    fake.samples[1] = base_sample();
    fake.samples[1].cpu.user = 200; fake.samples[1].cpu.system = 100;
    fake.samples[1].cpu.idle = 1700;                                 /* busy 300/2000 */
    fake.samples[1].mem.available_bytes = 500;                       /* 50.0% */
    fake.samples[1].disk.free_blocks = 500; fake.samples[1].disk.avail_blocks = 400;
    fake.samples[2] = base_sample(); fake.samples[2].ok_cpu = 0;      /* mid-loop failure */
    fake.samples[3] = base_sample();
    fake.samples[3].cpu.user = 250; fake.samples[3].cpu.system = 150;
    fake.samples[3].cpu.idle = 2100;                                 /* busy 400/2500 */
    fake.n = 4;
    Source src = { "Fake", fake_read, fake_release, &fake };

    CoreState core; core_init(&core);
    MetricValues v; RawSample raw;

    CHECK(source_read(&src, &raw) == 0, "fake read 1");
    core_compute(&core, &raw, 0, &v);
    CHECK(!v.has_cpu, "first Sample CPU is -- (no predecessor)");
    CHECK(v.has_mem && CLOSE(v.mem_pct, 75.0), "memory % = (1000-250)/1000");
    CHECK(v.has_disk && CLOSE(v.disk_pct, 53.3333), "disk % = 800/(800+700)");
    source_release(&src, &raw);

    CHECK(source_read(&src, &raw) == 0, "fake read 2");
    core_compute(&core, &raw, 2000000000LL, &v);
    CHECK(v.has_cpu && CLOSE(v.cpu_pct, 15.0), "CPU % = busy-delta 150 / total-delta 1000");
    CHECK(v.has_mem && CLOSE(v.mem_pct, 50.0), "memory % refreshes");
    CHECK(v.has_disk && CLOSE(v.disk_pct, 55.5556), "disk % = 500/(500+400)");
    source_release(&src, &raw);

    CHECK(source_read(&src, &raw) == 0, "fake read 3 (cpu failure)");
    core_compute(&core, &raw, 4000000000LL, &v);
    CHECK(!v.has_cpu, "failed CPU reading displays -- for that Sample");
    CHECK(v.has_mem, "other Metrics still compute during CPU failure");
    source_release(&src, &raw);

    CHECK(source_read(&src, &raw) == 0, "fake read 4");
    core_compute(&core, &raw, 6000000000LL, &v);
    CHECK(v.has_cpu && CLOSE(v.cpu_pct, 20.0),
          "CPU % after failure deltas against last good Sample (100/500)");
    source_release(&src, &raw);

    /* --- ticket #5: threshold Alerts, hysteresis, event log --- */
    {
        Config cfg; config_defaults(&cfg); /* cpu 80/90 */
        AlertStates st; alert_states_init(&st);
        AlertEvent ev[3];
        MetricValues mv; memset(&mv, 0, sizeof mv); mv.has_cpu = 1;
        struct { double pct; int has; int events; AlertState state; const char *msg; } seq[] = {
            {85, 1, 1, ALERT_WARN, "OK->WARN at 85 (>=80)"},
            {86, 1, 0, ALERT_WARN, "same state: no Alert"},
            {79, 1, 0, ALERT_WARN, "79 inside hysteresis band: still WARN"},
            {91, 1, 1, ALERT_CRIT, "WARN->CRIT at 91 (>=90)"},
            {89, 1, 0, ALERT_CRIT, "89 inside crit hysteresis: still CRIT"},
            {85, 1, 1, ALERT_WARN, "CRIT->WARN at 85 (<88)"},
            {79, 1, 0, ALERT_WARN, "79 still WARN (hysteresis)"},
            {77, 1, 1, ALERT_OK,   "recovery to OK at 77 (<78)"},
            {79, 1, 0, ALERT_OK,   "79 from OK: no Alert (below trigger)"},
            {95, 1, 1, ALERT_CRIT, "OK->CRIT directly at 95"},
            {50, 1, 1, ALERT_OK,   "CRIT->OK recovery at 50"},
            {99, 0, 0, ALERT_OK,   "-- Metric never Alerts"},
        };
        for (size_t i = 0; i < sizeof seq / sizeof seq[0]; i++) {
            mv.cpu_pct = seq[i].pct; mv.has_cpu = seq[i].has;
            int n = alert_update(&st, &mv, &cfg, ev, 3);
            CHECK(n == seq[i].events, seq[i].msg);
            CHECK(st.cpu == seq[i].state, seq[i].msg);
            if (n == 1 && seq[i].events == 1)
                CHECK(ev[0].to == seq[i].state && CLOSE(ev[0].value, seq[i].pct),
                      "event carries to-state and value");
        }
        /* event log: one timestamped line per Alert, exact shape */
        char dir[] = "/tmp/servmon-test-XXXXXX";
        CHECK(mkdtemp(dir) != NULL, "mkdtemp");
        EventLog lg;
        CHECK(eventlog_open(&lg, dir) == 0, "event log opens (dir exists)");
        AlertEvent e1 = {METRIC_CPU, ALERT_OK, ALERT_WARN, 87.3, 80};
        AlertEvent e2 = {METRIC_MEMORY, ALERT_WARN, ALERT_CRIT, 91.0, 90};
        eventlog_write(&lg, &e1); eventlog_write(&lg, &e2);
        eventlog_close(&lg);
        FILE *f = fopen(lg.path, "r");
        CHECK(f != NULL, "log file readable");
        char line[256]; int lines = 0, saw_warn = 0, saw_crit = 0;
        while (f && fgets(line, sizeof line, f)) {
            lines++;
            if (strstr(line, "[WARN] cpu=87.3% threshold=80%")) saw_warn = 1;
            if (strstr(line, "[CRIT] memory=91.0% threshold=90%")) saw_crit = 1;
            CHECK(line[0] == '[' && strchr(line, 'T'), "log line ISO-8601 timestamp");
        }
        if (f) fclose(f);
        CHECK(lines == 2, "exactly one log line per Alert");
        CHECK(saw_warn && saw_crit, "log lines carry level/Metric/value/threshold");
        remove(lg.path); rmdir(dir);
    }

    /* --- ticket #6: Summary report aggregation --- */
    {
        Config cfg; config_defaults(&cfg); /* warn cpu/mem 80, disk 85 */
        SummaryAgg agg; summary_init(&agg);
        MetricValues mv; memset(&mv, 0, sizeof mv);
        mv.has_cpu = 1; mv.has_mem = 1; mv.has_disk = 1;
        mv.cpu_pct = 10; mv.mem_pct = 90; mv.disk_pct = 10;
        summary_add(&agg, &mv, &cfg);
        mv.cpu_pct = 20; mv.mem_pct = 10; mv.disk_pct = 30;
        summary_add(&agg, &mv, &cfg);
        mv.cpu_pct = 30; mv.has_mem = 0; mv.disk_pct = 20;
        summary_add(&agg, &mv, &cfg); /* unavailable Metric not counted */
        CHECK(agg.cpu.count == 3 && CLOSE(agg.cpu.sum / 3, 20.0) && CLOSE(agg.cpu.peak, 30),
              "cpu average/peak/count over 3 Samples");
        CHECK(agg.mem.count == 2 && CLOSE(agg.mem.sum / 2, 50.0) && CLOSE(agg.mem.peak, 90),
              "memory aggregates skip -- Samples");
        CHECK(agg.cpu.over_warn == 0 && agg.mem.over_warn == 1,
              "over-warn counts pct >= warn threshold");
        char dir[] = "/tmp/servmon-sum-XXXXXX";
        CHECK(mkdtemp(dir) != NULL, "mkdtemp summary");
        SummaryReport rep;
        CHECK(summary_open(&rep, dir) == 0, "summary file opens");
        summary_flush(&rep, &agg, 1); /* partial */
        summary_close(&rep);
        FILE *f = fopen(rep.path, "r"); CHECK(f != NULL, "summary readable");
        char buf[2048]; size_t rd = f ? fread(buf, 1, sizeof buf - 1, f) : 0;
        if (f) fclose(f);
        buf[rd] = '\0';
        CHECK(strstr(buf, "Summary report") && strstr(buf, "(partial)"),
              "report labelled partial");
        CHECK(strstr(buf, "20.0%") && strstr(buf, "30.0%"), "cpu avg/peak in report");
        CHECK(strstr(buf, "50.0%"), "memory over-warn % in report");
        summary_reset(&agg);
        CHECK(agg.cpu.count == 0 && agg.mem.count == 0, "window resets after report");
        remove(rep.path); rmdir(dir);
    }

    /* --- ticket #7: per-process CPU deltas, ranking, vanishing --- */
    {
        ProcRaw pa[] = { {1, "alpha", 1000000000ULL, 250}, {2, "beta", 2000000000ULL, 500} };
        ProcRaw pb[] = { {1, "alpha", 1400000000ULL, 250}, {2, "beta", 3000000000ULL, 500},
                         {3, "gamma", 5000000000ULL, 100} };
        ProcRaw pc[] = { {1, "alpha", 1400000000ULL, 250}, {3, "gamma", 6000000000ULL, 100} };
        FakeCtx f2; memset(&f2, 0, sizeof f2);
        RawSample sA = base_sample(); sA.ok_cpu = 0; sA.procs = pa; sA.proc_count = 2;
        RawSample sB = base_sample(); sB.ok_cpu = 0; sB.procs = pb; sB.proc_count = 3;
        RawSample sC = base_sample(); sC.ok_cpu = 0; sC.procs = pc; sC.proc_count = 2;
        f2.samples[0] = sA; f2.samples[1] = sB; f2.samples[2] = sC; f2.n = 3;
        Source src2 = { "Fake2", fake_read, fake_release, &f2 };
        CoreState core2; core_init(&core2);
        MetricValues v2; RawSample raw;

        CHECK(source_read(&src2, &raw) == 0, "proc read A");
        core_compute(&core2, &raw, 0, &v2);
        CHECK(v2.proc_count == 2 && !v2.procs[0].has_cpu && !v2.procs[1].has_cpu,
              "first-seen processes display --");
        free(v2.procs); source_release(&src2, &raw);

        CHECK(source_read(&src2, &raw) == 0, "proc read B");
        core_compute(&core2, &raw, 2000000000LL, &v2);
        CHECK(v2.proc_count == 3, "all current processes present");
        CHECK(v2.procs[0].pid == 2 && v2.procs[0].has_cpu && CLOSE(v2.procs[0].cpu_pct, 50.0),
              "beta delta 1s/2s = 50%, ranked first");
        CHECK(v2.procs[1].pid == 1 && CLOSE(v2.procs[1].cpu_pct, 20.0), "alpha ranked second");
        CHECK(v2.procs[2].pid == 3 && !v2.procs[2].has_cpu, "new gamma --, ranked last");
        CHECK(v2.procs[0].has_mem_pct && CLOSE(v2.procs[0].mem_pct, 50.0),
              "process memory % = resident/total");
        free(v2.procs); source_release(&src2, &raw);

        CHECK(source_read(&src2, &raw) == 0, "proc read C");
        core_compute(&core2, &raw, 4000000000LL, &v2);
        CHECK(v2.proc_count == 2, "vanished beta absent, no stale row");
        CHECK(v2.procs[0].pid == 3 && CLOSE(v2.procs[0].cpu_pct, 50.0),
              "ranking re-sorts: gamma overtakes");
        CHECK(v2.procs[1].pid == 1 && v2.procs[1].has_cpu && CLOSE(v2.procs[1].cpu_pct, 0.0),
              "idle alpha measured 0%");
        free(v2.procs); source_release(&src2, &raw);
        core_release(&core2);
    }

    /* --- code-review fix: whole core end-to-end through the Source seam
     * (scripted raw -> percentages -> Alerts -> real log lines, and
     * Summary aggregates from the same computed Metrics) --- */
    {
        Config cfg; config_defaults(&cfg);
        cfg.cpu_warn = 10; /* cpu 15% delta below must Alert */
        FakeCtx f3; memset(&f3, 0, sizeof f3);
        RawSample s1 = base_sample();                        /* cpu --, mem 75% */
        RawSample s2 = base_sample();
        s2.cpu.user = 200; s2.cpu.system = 100; s2.cpu.idle = 1700; /* cpu 15% */
        RawSample s3 = base_sample();                        /* cpu 0%, mem 85% */
        s3.cpu.user = 200; s3.cpu.system = 100; s3.cpu.idle = 2700;
        s3.mem.available_bytes = 150;
        f3.samples[0] = s1; f3.samples[1] = s2; f3.samples[2] = s3; f3.n = 3;
        Source src3 = { "Fake3", fake_read, fake_release, &f3 };
        char dir[] = "/tmp/servmon-e2e-XXXXXX";
        CHECK(mkdtemp(dir) != NULL, "mkdtemp e2e");
        EventLog elog;
        CHECK(eventlog_open(&elog, dir) == 0, "e2e log opens in fresh dir");
        CoreState c3; core_init(&c3);
        AlertStates ast; alert_states_init(&ast);
        SummaryAgg sag; summary_init(&sag);
        int ev_counts[3] = {0, 0, 0};
        for (int k = 0; k < 3; k++) {
            RawSample raw; MetricValues mv;
            CHECK(source_read(&src3, &raw) == 0, "e2e read");
            core_compute(&c3, &raw, (int64_t)(k + 1) * 2000000000LL, &mv);
            AlertEvent evs[3];
            int n = alert_update(&ast, &mv, &cfg, evs, 3);
            ev_counts[k] = n;
            for (int i = 0; i < n; i++) eventlog_write(&elog, &evs[i]);
            summary_add(&sag, &mv, &cfg);
            free(mv.procs); source_release(&src3, &raw);
        }
        eventlog_close(&elog);
        CHECK(ev_counts[0] == 0 && ev_counts[1] == 1 && ev_counts[2] == 2,
              "e2e: Alerts only on computed transitions (s3: cpu recovery + mem warn)");
        FILE *f = fopen(elog.path, "r"); CHECK(f != NULL, "e2e log readable");
        char buf[1024]; size_t rd = f ? fread(buf, 1, sizeof buf - 1, f) : 0;
        if (f) fclose(f);
        buf[rd] = '\0';
        CHECK(strstr(buf, "[WARN] cpu=15.0% threshold=10%"),
              "e2e: log line from computed CPU delta");
        CHECK(strstr(buf, "[WARN] memory=85.0% threshold=80%"),
              "e2e: log line from computed memory %");
        CHECK(strstr(buf, "[OK] cpu=0.0% threshold=10%"),
              "e2e: recovery log line from computed CPU delta");
        CHECK(sag.cpu.count == 2 && CLOSE(sag.cpu.sum / 2, 7.5),
              "e2e: summary aggregates computed Metrics (15,0)");
        CHECK(sag.mem.count == 3 && CLOSE(sag.mem.sum / 3, 78.3333),
              "e2e: summary memory average");
        remove(elog.path); rmdir(dir);
        core_release(&c3);

        /* nested log directory is created (mkdir -p semantics) */
        char base[] = "/tmp/servmon-nest-XXXXXX";
        CHECK(mkdtemp(base) != NULL, "mkdtemp nest");
        char nested[256];
        snprintf(nested, sizeof nested, "%s/a/b/c", base);
        EventLog nlog;
        CHECK(eventlog_open(&nlog, nested) == 0, "nested log dir created");
        eventlog_close(&nlog);
        remove(nlog.path);
        rmdir(nested);
        snprintf(nested, sizeof nested, "%s/a/b", base); rmdir(nested);
        snprintf(nested, sizeof nested, "%s/a", base); rmdir(nested);
        rmdir(base);
    }

    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
