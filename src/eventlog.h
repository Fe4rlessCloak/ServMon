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

/* Creates log_dir if missing and opens servmon-<start time>.log inside it.
 * Returns 0 on success, -1 on failure (caller treats as fatal at startup). */
int eventlog_open(EventLog *lg, const char *log_dir);
void eventlog_write(EventLog *lg, const AlertEvent *ev);
void eventlog_close(EventLog *lg);

#endif
