/* Canned /proc files, exercised only through the Linux Source. */
#include "../src/source_linux.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <unistd.h>

static int checks, failures;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; \
    fprintf(stderr, "FAIL: %s (line %d)\n", #cond, __LINE__); } } while (0)

static void fixture(const char *path, const char *text) {
    FILE *f = fopen(path, "w");
    if (!f || fputs(text, f) < 0 || fclose(f)) {
        perror(path);
        exit(1);
    }
}

int main(void) {
    char dir[] = "/tmp/servmon-proc-XXXXXX";
    if (!mkdtemp(dir) || chdir(dir)) { perror("fixture directory"); return 1; }
    Source src = source_linux(dir);
    RawSample raw;

    fixture("stat", "cpu  4294967297 2 3 4 5 6 7 8 900 1000\ncpu0 0 0 0 0 0 0 0 0\n");
    fixture("meminfo", "MemAvailable:\t1024 kB\nMemFree: 2 kB\nMemTotal: 8388608 kB\n");
    CHECK(source_read(&src, &raw) == 0);
    CHECK(raw.ok_cpu && raw.cpu.user == 4294967297ULL && raw.cpu.nice == 2);
    CHECK(raw.cpu.system == 3 && raw.cpu.idle == 4 && raw.cpu.iowait == 5);
    CHECK(raw.cpu.irq == 6 && raw.cpu.softirq == 7 && raw.cpu.steal == 8);
    CHECK(raw.ok_mem && raw.mem.total_bytes == 8589934592ULL);
    CHECK(raw.mem.available_bytes == 1048576);
    source_release(&src, &raw);

    const char *bad_cpu[] = {
        "cpu0 1 2 3 4 5 6 7 8", "cpu 1 2 3 4\ncpu0 5 6 7 8",
        "cpu 1 2 3 4 5 6 7 -8", "cpu 1 2 3 4 5 6 7 18446744073709551616"
    };
    for (size_t i = 0; i < sizeof bad_cpu / sizeof *bad_cpu; i++) {
        fixture("stat", bad_cpu[i]);
        CHECK(source_read(&src, &raw) == 0 && !raw.ok_cpu && raw.ok_mem);
        source_release(&src, &raw);
    }
    fixture("stat", "cpu 1 2 3 4 5 6 7 8\n");
    const char *bad_mem[] = {
        "MemTotal: 42 kB\nMemFree: 4 kB", "MemAvailable: 0 kB",
        "MemTotal: 42 kB\nMemAvailable: 5 MB", "MemTotal: 18014398509481984 kB\nMemAvailable: 0 kB"
    };
    for (size_t i = 0; i < sizeof bad_mem / sizeof *bad_mem; i++) {
        fixture("meminfo", bad_mem[i]);
        CHECK(source_read(&src, &raw) == 0 && raw.ok_cpu && !raw.ok_mem);
        source_release(&src, &raw);
    }
    fixture("meminfo", "MemTotal: 42 kB\nMemAvailable: 0 kB\n");
    CHECK(source_read(&src, &raw) == 0 && raw.ok_cpu && raw.ok_mem);
    CHECK(raw.mem.available_bytes == 0);
    source_release(&src, &raw);
    fixture("meminfo", "MemTotal: 42 kB\nMemAvailable: 100 kB\n");
    CHECK(source_read(&src, &raw) == 0 && raw.ok_cpu && raw.ok_mem);
    CHECK(raw.mem.total_bytes == 42 * 1024 && raw.mem.available_bytes == 100 * 1024);
    source_release(&src, &raw);
    fixture("meminfo", "MemTotal: 0 kB\nMemAvailable: 0 kB\n");
    CHECK(source_read(&src, &raw) == 0 && raw.ok_cpu && raw.ok_mem);
    CHECK(raw.mem.total_bytes == 0 && raw.mem.available_bytes == 0);
    source_release(&src, &raw);

    /* Fields 14 and 15 are utime and stime. comm may contain ')' or LF. */
    CHECK(mkdir("42", 0700) == 0 && mkdir("43", 0700) == 0);
    fixture("42/stat", "42 (short )\n name) S 1 2 3 4 -1 6 7 8 9 10 25 50 123 456\n");
    fixture("42/status", "Name:\tlong worker name from status\nVmSize: 88 kB\nVmRSS:\t17 kB\n");
    CHECK(symlink("42", "42x") == 0 && symlink("42", "self") == 0);
    fixture("43/stat", "43 (other) R 1 2 3 4 5 6 7 8 9 10 100 200\n");
    /* Listed pid with stat but no status simulates an exit during the scan. */
    CHECK(source_read(&src, &raw) == 0 && raw.procs_ok && raw.proc_count == 1);
    if (raw.proc_count == 1) {
        const ProcRaw *p = raw.procs;
        CHECK(p->pid == 42 && !strcmp(p->name, "long worker name from status"));
        CHECK(p->resident_bytes == 17 * 1024);
        CHECK(p->cpu_time_ns == 75000000000ULL / sysconf(_SC_CLK_TCK));
    }
    struct statvfs fs;
    CHECK(raw.ok_disk && statvfs("/", &fs) == 0 &&
          raw.disk.total_blocks == fs.f_blocks && raw.disk.block_size == fs.f_frsize);
    CHECK(raw.disk.avail_blocks <= raw.disk.free_blocks && raw.disk.free_blocks <= raw.disk.total_blocks);
    source_release(&src, &raw);
    CHECK(!raw.procs && raw.proc_count == 0);

    fixture("43/status", "VmRSS: 0 kB\nName: other\n");
    CHECK(source_read(&src, &raw) == 0 && raw.procs_ok && raw.proc_count == 2);
    source_release(&src, &raw);
    /* A FIFO lets the fixture disappear after stat opens, without sleeps. */
    unlink("43/stat");
    if (mkfifo("43/stat", 0600)) { perror("mkfifo"); return 1; }
    pid_t writer = fork();
    if (writer < 0) { perror("fork"); return 1; }
    if (writer == 0) {
        alarm(5);
        FILE *f = fopen("43/stat", "w");
        if (!f || unlink("43/status") || unlink("43/stat") || rmdir("43")) _exit(1);
        fputs("43 (other) R 1 2 3 4 5 6 7 8 9 10 100 200\n", f);
        _exit(fclose(f) != 0);
    }
    CHECK(source_read(&src, &raw) == 0 && raw.procs_ok && raw.proc_count == 1 &&
          raw.procs[0].pid == 42);
    source_release(&src, &raw);
    int status;
    CHECK(waitpid(writer, &status, 0) == writer && WIFEXITED(status) && !WEXITSTATUS(status));

    fixture("42/status", "Name:\tkworker\nKthread:\t1\n");
    CHECK(source_read(&src, &raw) == 0 && raw.proc_count == 1 &&
          raw.procs[0].resident_bytes == 0 &&
          raw.procs[0].cpu_time_ns == 75000000000ULL / sysconf(_SC_CLK_TCK));
    source_release(&src, &raw);
    const char *incomplete[] = {
        "Name: user\nKthread: 0\n", "Name: user\n", "VmRSS: 1 kB\n",
        "Name: kworker\nKthread: 1\nVmRSS: bad kB\n"
    };
    for (size_t i = 0; i < sizeof incomplete / sizeof *incomplete; i++) {
        fixture("42/status", incomplete[i]);
        CHECK(source_read(&src, &raw) == 0 && raw.procs_ok && !raw.proc_count);
        source_release(&src, &raw);
    }
    const char *unnamed[] = { "Name:\nVmRSS: 1 kB\n", "Name:\t  \t\nVmRSS: 1 kB\n" };
    for (size_t i = 0; i < sizeof unnamed / sizeof *unnamed; i++) {
        fixture("42/status", unnamed[i]);
        CHECK(source_read(&src, &raw) == 0 && raw.proc_count == 1 &&
              !strcmp(raw.procs[0].name, "?") && raw.procs[0].resident_bytes == 1024);
        source_release(&src, &raw);
    }

    fixture("42/status", "Name:\tworker\033[2J\nVmRSS: 1 kB\n");
    CHECK(source_read(&src, &raw) == 0 && raw.proc_count == 1 &&
          !strcmp(raw.procs[0].name, "worker?[2J"));
    source_release(&src, &raw);
    fixture("42/status", "Name:\tworker\nVmRSS: -1 kB\n");
    CHECK(source_read(&src, &raw) == 0 && raw.procs_ok && !raw.proc_count);
    source_release(&src, &raw);
    unlink("42/status");
    CHECK(mkdir("43", 0700) == 0);
    fixture("43/status", "Name: other\nVmRSS: 1 kB\n");
    fixture("43/stat", "43 (bad) S 1 2 3\n");
    CHECK(source_read(&src, &raw) == 0 && raw.procs_ok && !raw.proc_count && raw.ok_cpu);
    source_release(&src, &raw);
    unlink("42x"); unlink("self");
    unlink("42/stat"); unlink("43/stat"); unlink("43/status");
    CHECK(rmdir("42") == 0 && rmdir("43") == 0);
    unlink("stat");
    unlink("meminfo");
    CHECK(source_read(&src, &raw) == 0 && !raw.ok_cpu && !raw.ok_mem);
    source_release(&src, &raw);
    CHECK(chdir("/") == 0 && rmdir(dir) == 0);
    CHECK(source_read(&src, &raw) == 0 && !raw.ok_cpu && !raw.ok_mem && !raw.procs_ok && raw.ok_disk);
    source_release(&src, &raw);
    printf("Linux Source: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
