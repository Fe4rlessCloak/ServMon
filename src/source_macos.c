/* macOS Source: returns raw cumulative values only (Source contract).
 * CPU ticks from Mach host_processor_info, memory totals from sysctl +
 * host_statistics64, disk counts from statfs("/"). Processes (#7). */
#include "source.h"
#include <mach/mach.h>
#include <mach/host_info.h>
#include <mach/vm_statistics.h>
#include <sys/sysctl.h>
#include <sys/mount.h>
#include <libproc.h>
#include <stdio.h>
#include <sys/proc_info.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* Processes via libproc: pidinfo gives cumulative user/system CPU time
 * (nanoseconds) and resident size; the display name is the basename of
 * the executable path (proc_name's p_comm is truncated). A pid that
 * vanishes between listing and pidinfo is skipped silently. */
static void fill_procs(RawSample *out) {
    int bytes = proc_listallpids(NULL, 0);
    if (bytes <= 0) return;
    pid_t *pids = malloc((size_t)bytes);
    if (!pids) return;
    int n = proc_listallpids(pids, bytes);
    if (n <= 0) { free(pids); return; }
    size_t cap = (size_t)bytes / sizeof(pid_t);
    if ((size_t)n > cap) n = (int)cap;
    ProcRaw *arr = NULL; size_t count = 0;
    for (int i = 0; i < n; i++) {
        pid_t pid = pids[i];
        if (pid <= 0) continue;
        struct proc_taskinfo ti;
        if (proc_pidinfo(pid, PROC_PIDTASKINFO, 0, &ti, sizeof ti) != (int)sizeof ti)
            continue; /* vanished mid-scan */
        ProcRaw *grown = realloc(arr, (count + 1) * sizeof *arr);
        if (!grown) break;
        arr = grown;
        ProcRaw *p = &arr[count++];
        memset(p, 0, sizeof *p);
        p->pid = pid;
        p->cpu_time_ns = ti.pti_total_user + ti.pti_total_system;
        p->resident_bytes = ti.pti_resident_size;
        char path[1024];
        const char *name = "?";
        if (proc_pidpath(pid, path, sizeof path) > 0) {
            const char *slash = strrchr(path, '/');
            name = slash ? slash + 1 : path;
        } else {
            char comm[64];
            if (proc_name(pid, comm, sizeof comm) > 0) {
                /* copy before path buffer reuse below */
                snprintf(p->name, sizeof p->name, "%s", comm);
                name = NULL;
            }
        }
        if (name) snprintf(p->name, sizeof p->name, "%s", name);
    }
    free(pids);
    out->procs = arr; out->proc_count = count; out->procs_ok = 1;
}

static int macos_read(void *ctx, RawSample *out) {
    (void)ctx;
    memset(out, 0, sizeof *out);

    /* CPU: sum per-processor load ticks across all cores. */
    natural_t ncpu = 0;
    processor_info_array_t info = NULL;
    mach_msg_type_number_t info_count = 0;
    if (host_processor_info(mach_host_self(), PROCESSOR_CPU_LOAD_INFO,
                            &ncpu, &info, &info_count) == KERN_SUCCESS) {
        /* info_count is in natural_t units */
        for (natural_t i = 0; i < ncpu; i++) {
            processor_cpu_load_info_t cpu =
                (processor_cpu_load_info_t)((uintptr_t)info +
                    i * PROCESSOR_CPU_LOAD_INFO_COUNT * sizeof(natural_t));
            out->cpu.user += cpu->cpu_ticks[CPU_STATE_USER];
            out->cpu.system += cpu->cpu_ticks[CPU_STATE_SYSTEM];
            out->cpu.idle += cpu->cpu_ticks[CPU_STATE_IDLE];
            out->cpu.nice += cpu->cpu_ticks[CPU_STATE_NICE];
        }
        out->ok_cpu = 1;
        vm_deallocate(mach_task_self(), (vm_address_t)info,
                      info_count * sizeof(natural_t));
    }

    /* Memory: total from sysctl; used = active + wired + compressor pages. */
    uint64_t total = 0; size_t len = sizeof total;
    vm_statistics64_data_t vm; mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
    long page = sysconf(_SC_PAGESIZE);
    if (sysctlbyname("hw.memsize", &total, &len, NULL, 0) == 0 && page > 0 &&
        host_statistics64(mach_host_self(), HOST_VM_INFO64, (host_info64_t)&vm, &count) == KERN_SUCCESS) {
        uint64_t used_pages = (uint64_t)vm.active_count + vm.wire_count + vm.compressor_page_count;
        uint64_t used = used_pages * (uint64_t)page;
        out->mem.total_bytes = total;
        out->mem.available_bytes = used < total ? total - used : 0;
        out->ok_mem = 1;
    }

    /* Disk: root filesystem block counts. */
    struct statfs fs;
    if (statfs("/", &fs) == 0) {
        out->disk.total_blocks = fs.f_blocks;
        out->disk.free_blocks = fs.f_bfree;
        out->disk.avail_blocks = fs.f_bavail;
        out->disk.block_size = fs.f_bsize;
        out->ok_disk = 1;
    }

    fill_procs(out);
    return 0;
}

static void macos_release(void *ctx, RawSample *out) {
    (void)ctx; free(out->procs); out->procs = NULL; out->proc_count = 0;
}

Source source_platform(void) {
    Source s = { "macOS (sysctl/Mach)", macos_read, macos_release, NULL };
    return s;
}
