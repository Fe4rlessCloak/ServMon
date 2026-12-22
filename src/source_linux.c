#include "source_linux.h"
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/statvfs.h>
#include <unistd.h>

static FILE *open_proc_file(int dir, const char *name) {
    int fd = openat(dir, name, O_RDONLY);
    if (fd < 0) return NULL;
    FILE *f = fdopen(fd, "r");
    if (!f) close(fd);
    return f;
}

/* Consume one unsigned decimal field, rejecting signs and partial tokens. */
static int parse_u64_field(char **cursor, uint64_t *out) {
    char *p = *cursor;
    while (isspace((unsigned char)*p)) p++;
    if (!isdigit((unsigned char)*p)) return 0;
    errno = 0;
    uint64_t value = strtoull(p, cursor, 10);
    if (errno || (**cursor && !isspace((unsigned char)**cursor))) return 0;
    *out = value;
    return 1;
}

static int read_cpu(int root, CpuTicks *cpu) {
    FILE *f = open_proc_file(root, "stat");
    if (!f) return 0;
    char *line = NULL;
    size_t cap = 0;
    int ok = getline(&line, &cap, f) > 3 && !strncmp(line, "cpu", 3)
             && isspace((unsigned char)line[3]);
    if (ok) {
        char *p = line + 3;
        /* Ignore guest fields already included in user and nice. */
        ok = parse_u64_field(&p, &cpu->user) && parse_u64_field(&p, &cpu->nice) &&
             parse_u64_field(&p, &cpu->system) && parse_u64_field(&p, &cpu->idle) &&
             parse_u64_field(&p, &cpu->iowait) && parse_u64_field(&p, &cpu->irq) &&
             parse_u64_field(&p, &cpu->softirq) && parse_u64_field(&p, &cpu->steal);
    }
    free(line);
    fclose(f);
    return ok;
}

static int kb_to_bytes(char *p, uint64_t *bytes) {
    uint64_t kb;
    if (!parse_u64_field(&p, &kb) || kb > UINT64_MAX / 1024) return 0;
    p += strspn(p, " \t");
    if (strncmp(p, "kB", 2) || p[2 + strspn(p + 2, " \t\r\n")]) return 0;
    *bytes = kb * 1024;
    return 1;
}

static int read_memory(int root, MemRaw *mem) {
    FILE *f = open_proc_file(root, "meminfo");
    if (!f) return 0;
    char *line = NULL;
    size_t cap = 0;
    int total = 0, available = 0;
    while (getline(&line, &cap, f) >= 0) {
        if (!strncmp(line, "MemTotal:", 9))
            total = kb_to_bytes(line + 9, &mem->total_bytes);
        else if (!strncmp(line, "MemAvailable:", 13))
            available = kb_to_bytes(line + 13, &mem->available_bytes);
        if (total && available) break;
    }
    free(line);
    fclose(f);
    return total && available;
}

static int parse_process_time(char *stat, uint64_t ticks_per_sec, ProcRaw *proc) {
    /* Field 2 (comm) can contain spaces, closing parentheses and newlines. */
    uint64_t pid, user, system;
    if (!parse_u64_field(&stat, &pid) || pid != (uint64_t)proc->pid || strncmp(stat, " (", 2))
        return 0;
    char *p = strrchr(stat, ')');
    if (!p || p[1] != ' ') return 0;
    p += 2;
    for (int field = 3; field < 14; field++) {
        p += strcspn(p, " \t");
        p += strspn(p, " \t");
    }
    if (!parse_u64_field(&p, &user) || !parse_u64_field(&p, &system) || user > UINT64_MAX - system)
        return 0;
    /* Split whole seconds first so long-lived processes don't overflow. */
    uint64_t ticks = user + system;
    uint64_t fraction = (ticks % ticks_per_sec) * 1000000000 / ticks_per_sec;
    if (ticks / ticks_per_sec > (UINT64_MAX - fraction) / 1000000000) return 0;
    proc->cpu_time_ns = ticks / ticks_per_sec * 1000000000 + fraction;
    return 1;
}

static int read_process(int dir, uint64_t ticks_per_sec, ProcRaw *proc) {
    FILE *f = open_proc_file(dir, "stat");
    if (!f) return 0;
    char *line = NULL;
    size_t cap = 0;
    int ok = getdelim(&line, &cap, '\0', f) > 0 && !ferror(f) &&
             parse_process_time(line, ticks_per_sec, proc);
    fclose(f);
    int have_name = 0, rss = 0, kernel_thread = 0;
    if (ok && (f = open_proc_file(dir, "status"))) {
        while (getline(&line, &cap, f) >= 0) {
            if (!strncmp(line, "Name:", 5)) {
                char *name = line + 5;
                have_name = 1;
                while (isspace((unsigned char)*name)) name++;
                name[strcspn(name, "\r\n")] = '\0';
                snprintf(proc->name, sizeof proc->name, "%s", *name ? name : "?");
                /* Keep a process name from issuing terminal commands. */
                for (char *p = proc->name; *p; p++)
                    if (iscntrl((unsigned char)*p)) *p = '?';
            } else if (!strncmp(line, "Kthread:", 8)) {
                char *p = line + 8;
                uint64_t flag;
                kernel_thread = parse_u64_field(&p, &flag) && flag == 1 && !p[strspn(p, " \t\r\n")];
            } else if (!strncmp(line, "VmRSS:", 6)) {
                rss = kb_to_bytes(line + 6, &proc->resident_bytes);
                if (!rss) { ok = 0; break; }
            }
            if (have_name && rss) break;
        }
        if (ferror(f)) ok = 0;
        fclose(f);
    }
    free(line);
    /* Kernel threads without an address space omit VmRSS. ProcRaw starts zeroed. */
    return ok && have_name && (rss || kernel_thread);
}

static void fill_procs(DIR *root, RawSample *out) {
    long ticks_per_sec = sysconf(_SC_CLK_TCK);
    if (ticks_per_sec <= 0 || ticks_per_sec > INT_MAX) return;
    ProcRaw *arr = NULL;
    size_t count = 0, cap = 0;
    for (;;) {
        errno = 0;
        struct dirent *entry = readdir(root);
        if (!entry) {
            if (errno) { free(arr); return; }
            break;
        }
        char *p = entry->d_name;
        uint64_t pid;
        if (*p < '1' || *p > '9' || !parse_u64_field(&p, &pid) || *p || pid > INT_MAX)
            continue;
        int dir = openat(dirfd(root), entry->d_name, O_RDONLY | O_DIRECTORY);
        if (dir < 0) continue;
        ProcRaw proc = { .pid = (int)pid };
        int ok = read_process(dir, ticks_per_sec, &proc);
        close(dir);
        if (!ok) continue; /* Process vanished or became unreadable. */
        if (count == cap) {
            if (cap > SIZE_MAX / sizeof *arr / 2) { free(arr); return; }
            cap = cap ? cap * 2 : 32;
            ProcRaw *grown = realloc(arr, cap * sizeof *arr);
            if (!grown) { free(arr); return; }
            arr = grown;
        }
        arr[count++] = proc;
    }
    out->procs = arr;
    out->proc_count = count;
    out->procs_ok = 1;
}

static int linux_read(void *ctx, RawSample *out) {
    memset(out, 0, sizeof *out);
    struct statvfs fs;
    if (statvfs("/", &fs) == 0) {
        out->disk = (DiskRaw){ fs.f_blocks, fs.f_bfree, fs.f_bavail, fs.f_frsize };
        out->ok_disk = 1;
    }
    DIR *root = opendir(ctx);
    if (root) {
        out->ok_cpu = read_cpu(dirfd(root), &out->cpu);
        out->ok_mem = read_memory(dirfd(root), &out->mem);
        fill_procs(root, out);
        closedir(root);
    }
    return 0;
}

static void linux_release(void *ctx, RawSample *out) {
    (void)ctx;
    free(out->procs);
    out->procs = NULL;
    out->proc_count = 0;
}

Source source_linux(const char *proc_root) {
    Source s = { "Linux (/proc)", linux_read, linux_release, (void *)proc_root };
    return s;
}

Source source_platform(void) { return source_linux("/proc"); }
