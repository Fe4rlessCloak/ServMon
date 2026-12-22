#include "source_linux.h"
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static FILE *open_field(int dir, const char *name) {
    int fd = openat(dir, name, O_RDONLY);
    if (fd < 0) return NULL;
    FILE *f = fdopen(fd, "r");
    if (!f) close(fd);
    return f;
}

/* Consume one unsigned decimal field, rejecting signs and partial tokens. */
static int counter(char **cursor, uint64_t *out) {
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
    FILE *f = open_field(root, "stat");
    if (!f) return 0;
    char *line = NULL;
    size_t cap = 0;
    int ok = getline(&line, &cap, f) > 3 && !strncmp(line, "cpu", 3)
             && isspace((unsigned char)line[3]);
    if (ok) {
        char *p = line + 3;
        /* Ignore guest fields already included in user and nice. */
        ok = counter(&p, &cpu->user) && counter(&p, &cpu->nice) &&
             counter(&p, &cpu->system) && counter(&p, &cpu->idle) &&
             counter(&p, &cpu->iowait) && counter(&p, &cpu->irq) &&
             counter(&p, &cpu->softirq) && counter(&p, &cpu->steal);
    }
    free(line);
    fclose(f);
    return ok;
}

static int kb_to_bytes(char *p, uint64_t *bytes) {
    uint64_t kb;
    if (!counter(&p, &kb) || kb > UINT64_MAX / 1024) return 0;
    p += strspn(p, " \t");
    if (strncmp(p, "kB", 2) || p[2 + strspn(p + 2, " \t\r\n")]) return 0;
    *bytes = kb * 1024;
    return 1;
}

static int read_memory(int root, MemRaw *mem) {
    FILE *f = open_field(root, "meminfo");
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
    return total && available && mem->total_bytes > 0 &&
           mem->available_bytes <= mem->total_bytes;
}

static int linux_read(void *ctx, RawSample *out) {
    memset(out, 0, sizeof *out);
    DIR *root = opendir(ctx);
    if (root) {
        out->ok_cpu = read_cpu(dirfd(root), &out->cpu);
        out->ok_mem = read_memory(dirfd(root), &out->mem);
        closedir(root);
    }
    return 0;
}

Source source_linux(const char *proc_root) {
    Source s = { "Linux (/proc)", linux_read, NULL, (void *)proc_root };
    return s;
}

Source source_platform(void) { return source_linux("/proc"); }
