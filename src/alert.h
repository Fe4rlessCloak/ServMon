#ifndef SERVMON_ALERT_H
#define SERVMON_ALERT_H

#include "config.h"
#include "core.h"

/* Threshold state machine with 2-point hysteresis. An Alert is a state
 * CHANGE only; repeated Samples in the same state produce no event. */
typedef enum { ALERT_OK = 0, ALERT_WARN, ALERT_CRIT } AlertState;

typedef struct { AlertState cpu, mem, disk; } AlertStates;

typedef enum { METRIC_CPU = 0, METRIC_MEMORY = 1, METRIC_DISK = 2,
               METRIC_COUNT = 3 } MetricId;

typedef struct {
    MetricId metric;
    AlertState from, to;
    double value;     /* Metric % at the transition */
    double threshold; /* threshold crossed (see alert.c) */
} AlertEvent;

void alert_states_init(AlertStates *st);
const char *alert_metric_name(MetricId metric);
const char *alert_level_name(AlertState s); /* WARN / CRIT / OK */
/* Evaluate all available Metrics; appends one event per state change to
 * events[] (max_events entries) and returns the number of events. */
int alert_update(AlertStates *st, const MetricValues *v, const Config *cfg,
                 AlertEvent *events, int max_events);

#endif
