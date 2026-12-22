#include "eventlog.h"
#include <errno.h>
#include <sys/stat.h>
#include <time.h>

int eventlog_open(EventLog *lg, const char *log_dir) {
    lg->fp = NULL; lg->path[0] = '\0';
    if (mkdir(log_dir, 0755) != 0 && errno != EEXIST) return -1;
    char ts[32]; time_t now = time(NULL); struct tm tmv;
    if (!localtime_r(&now, &tmv)) return -1;
    strftime(ts, sizeof ts, "%Y%m%d-%H%M%S", &tmv);
    snprintf(lg->path, sizeof lg->path, "%s/servmon-%s.log", log_dir, ts);
    lg->fp = fopen(lg->path, "a");
    return lg->fp ? 0 : -1;
}

void eventlog_write(EventLog *lg, const AlertEvent *ev) {
    if (!lg->fp) return;
    char ts[32]; time_t now = time(NULL); struct tm tmv;
    if (!localtime_r(&now, &tmv)) return;
    strftime(ts, sizeof ts, "%Y-%m-%dT%H:%M:%S", &tmv);
    fprintf(lg->fp, "[%s] [%s] %s=%.1f%% threshold=%g%%\n", ts,
            alert_level_name(ev->to), alert_metric_name(ev->metric),
            ev->value, ev->threshold);
    fflush(lg->fp);
}

void eventlog_close(EventLog *lg) {
    if (lg->fp) { fclose(lg->fp); lg->fp = NULL; }
}
