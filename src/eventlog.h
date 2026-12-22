#ifndef SERVMON_EVENTLOG_H
#define SERVMON_EVENTLOG_H

#include <stdio.h>
#include "alert.h"

/* Timestamped event log: one line per Alert state change, e.g.
 * [2026-12-23T10:00:00] [WARN] cpu=87.3% threshold=80% */
typedef struct {
    FILE *fp;
    char path[512];
} EventLog;

/* Formats one Alert without timestamp: "[WARN] cpu=87.3% threshold=80%". */
void eventlog_format(const AlertEvent *ev, char *buf, size_t len);
/* Creates log_dir if missing (nested too) and opens
 * servmon-<start time>-<pid>.log inside it.
 * Returns 0 on success, -1 on failure (caller treats as fatal at startup). */
int eventlog_open(EventLog *lg, const char *log_dir);
void eventlog_write(EventLog *lg, const AlertEvent *ev);
void eventlog_close(EventLog *lg);

#endif
