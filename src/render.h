#ifndef SERVMON_RENDER_H
#define SERVMON_RENDER_H

#include <stdio.h>
#include "alert.h"
#include "core.h"

/* Render one Sample: header (Source label, host, time), one line per
 * system Metric with its Alert state, footer with the most recent Alert.
 * Colour (yellow WARN / red CRIT) is emitted only when color != 0;
 * state text [OK]/[WARN]/[CRIT] is always present. */
void render_sample(FILE *out, const char *source_label,
                   const MetricValues *v, const AlertStates *st,
                   const char *last_alert, int color,
                   long next_summary_in_sec, /* <0: omit countdown */
                   int top_n,
                   int show_quit_hint);     /* footer: loop mode only */

#endif
