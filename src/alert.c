#include "alert.h"
#include <string.h>

#define HYSTERESIS 2.0

void alert_states_init(AlertStates *st) { memset(st, 0, sizeof *st); }

const char *alert_metric_name(MetricId metric) {
    static const char *names[] = { "cpu", "memory", "disk" };
    return (metric >= 0 && metric < METRIC_COUNT) ? names[metric] : "?";
}
const char *alert_level_name(AlertState s) {
    return s == ALERT_CRIT ? "CRIT" : s == ALERT_WARN ? "WARN" : "OK";
}

static AlertState next_state(AlertState cur, double pct, double warn, double crit) {
    if (pct >= crit) return ALERT_CRIT;
    if (cur == ALERT_CRIT && pct >= crit - HYSTERESIS) return ALERT_CRIT;
    if (pct >= warn) return ALERT_WARN;
    if (cur != ALERT_OK && pct >= warn - HYSTERESIS) return ALERT_WARN;
    return ALERT_OK;
}

static int eval_one(MetricId metric, AlertState *cur, int has, double pct,
                    double warn, double crit, AlertEvent *ev) {
    if (!has) return 0; /* "--" Metrics never Alert and keep their state */
    AlertState nxt = next_state(*cur, pct, warn, crit);
    if (nxt == *cur) return 0;
    ev->metric = metric; ev->from = *cur; ev->to = nxt; ev->value = pct;
    /* The threshold that was crossed: crit whenever crit is involved in
     * the transition (escalation to, or drop from, CRIT), else warn. */
    ev->threshold = (nxt == ALERT_CRIT || *cur == ALERT_CRIT) ? crit : warn;
    *cur = nxt;
    return 1;
}

int alert_update(AlertStates *st, const MetricValues *v, const Config *cfg,
                 AlertEvent *events, int max_events) {
    int n = 0;
    AlertEvent tmp;
    struct { AlertState *cur; int has; double pct, warn, crit; } m[3] = {
        { &st->cpu,  v->has_cpu,  v->cpu_pct,  cfg->cpu_warn,  cfg->cpu_crit },
        { &st->mem,  v->has_mem,  v->mem_pct,  cfg->mem_warn,  cfg->mem_crit },
        { &st->disk, v->has_disk, v->disk_pct, cfg->disk_warn, cfg->disk_crit },
    };
    for (int i = 0; i < 3; i++) {
        if (eval_one((MetricId)i, m[i].cur, m[i].has, m[i].pct, m[i].warn, m[i].crit, &tmp)) {
            if (n < max_events) events[n] = tmp;
            n++;
        }
    }
    return n;
}
