/* Fake-Source tests at the Source seam (Spec #1, ticket #3).
 * Scripted raw readings in, computed Metric percentages out. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../src/source.h"
#include "../src/core.h"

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

    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
