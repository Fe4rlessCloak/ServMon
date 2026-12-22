#include "eventlog.h"
#include "pathutil.h"
#include <time.h>

/* "[WARN] cpu=87.3% threshold=80%" — shared by the log line (which adds
 * a timestamp prefix) and the dashboard's Last Alert footer. */
void eventlog_format(const AlertEvent *ev, char *buf, size_t len) {
    snprintf(buf, len, "[%s] %s=%.1f%% threshold=%g%%",
             alert_level_name(ev->to), alert_metric_name(ev->metric),
             ev->value, ev->threshold);
}

int eventlog_open(EventLog *lg, const char *log_dir) {
    lg->fp = NULL; lg->path[0] = '\0';
    if (pathutil_ensure_dir(log_dir) != 0) return -1;
    return pathutil_open_timestamped(log_dir, "servmon", ".log",
                                     &lg->fp, lg->path, sizeof lg->path);
}

void eventlog_write(EventLog *lg, const AlertEvent *ev) {
    if (!lg->fp) return;
    char ts[32]; char line[128]; time_t now = time(NULL); struct tm tmv;
    if (!localtime_r(&now, &tmv)) return;
    strftime(ts, sizeof ts, "%Y-%m-%dT%H:%M:%S", &tmv);
    eventlog_format(ev, line, sizeof line);
    fprintf(lg->fp, "[%s] %s\n", ts, line);
    fflush(lg->fp);
}

void eventlog_close(EventLog *lg) {
    if (lg->fp) { fclose(lg->fp); lg->fp = NULL; }
}
