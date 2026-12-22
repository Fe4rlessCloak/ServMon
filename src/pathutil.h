#ifndef SERVMON_PATHUTIL_H
#define SERVMON_PATHUTIL_H

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* mkdir -p for log_dir: creates every missing component (ticket #5
 * acceptance: "log directory (created if missing)"). Returns 0 on
 * success (EEXIST ok), -1 on failure. */
static inline int pathutil_ensure_dir(const char *path) {
    char buf[512];
    size_t len = strlen(path);
    if (len == 0 || len >= sizeof buf) return -1;
    memcpy(buf, path, len + 1);
    for (size_t i = 1; i < len; i++) {
        if (buf[i] == '/') {
            buf[i] = '\0';
            if (mkdir(buf, 0755) != 0 && errno != EEXIST) return -1;
            buf[i] = '/';
        }
    }
    if (mkdir(buf, 0755) != 0 && errno != EEXIST) return -1;
    return 0;
}

/* Opens <dir>/<prefix>-<YYYYMMDD-HHMMSS>-<pid><ext> for appending.
 * The pid suffix gives each run its own evidence file even when two
 * runs start in the same second. Returns 0 on success. */
static inline int pathutil_open_timestamped(const char *dir, const char *prefix,
                                            const char *ext, FILE **out,
                                            char *pathbuf, size_t pathbuf_len) {
    char ts[32]; time_t now = time(NULL); struct tm tmv;
    if (!localtime_r(&now, &tmv)) return -1;
    strftime(ts, sizeof ts, "%Y%m%d-%H%M%S", &tmv);
    snprintf(pathbuf, pathbuf_len, "%s/%s-%s-%ld%s", dir, prefix, ts,
             (long)getpid(), ext);
    *out = fopen(pathbuf, "a");
    return *out ? 0 : -1;
}

#endif
