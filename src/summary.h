#ifndef SERVMON_SUMMARY_H
#define SERVMON_SUMMARY_H

#include <stdio.h>
#include <time.h>
#include "config.h"
#include "core.h"

/* Per-Metric window aggregates for a Summary report. Samples with no
 * value ("--") are not counted for that Metric. */
typedef struct { double sum, peak; long count, over_warn; } MetricAgg;

typedef struct {
    MetricAgg cpu, mem, disk;
    time_t window_start;
} SummaryAgg;

void summary_init(SummaryAgg *agg);
void summary_reset(SummaryAgg *agg);
void summary_add(SummaryAgg *agg, const MetricValues *v, const Config *cfg);
int summary_total_count(const SummaryAgg *agg);

/* Separate summary file: servmon-summary-<run start>.txt in the log dir. */
typedef struct { FILE *fp; char path[512]; } SummaryReport;

int summary_open(SummaryReport *rep, const char *log_dir);
/* Writes one report block for the current window (labelled partial when
 * the window ended early). Does not reset the aggregates. */
void summary_flush(SummaryReport *rep, const SummaryAgg *agg, int partial);
void summary_close(SummaryReport *rep);

#endif
