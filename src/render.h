#ifndef SERVMON_RENDER_H
#define SERVMON_RENDER_H

#include <stdio.h>
#include "core.h"

/* Plain-text rendering of one Sample. Never emits ANSI escapes;
 * caller decides TTY colour/redraw handling (ticket #4+). */
void render_sample_plain(FILE *out, const char *source_label,
                         const MetricValues *v);

#endif
