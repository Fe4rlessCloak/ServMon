#include <stdio.h>
#include <stdlib.h>
#include "config.h"
#include "core.h"
#include "source.h"
#include "render.h"

int main(int argc, char **argv) {
    Config cfg; config_defaults(&cfg);
    int pr = config_parse(&cfg, argc, argv);
    if (pr == 1) { config_usage(argv[0]); return 0; }
    if (pr == 2) return 2;

    Source src = source_platform();
    if (!cfg.once) {
        fprintf(stderr, "servmon: continuous loop arrives in ticket #4; "
                        "use --once for now\n");
        config_usage(argv[0]);
        return 2;
    }
    CoreState core; core_init(&core);
    RawSample raw; MetricValues v;
    if (source_read(&src, &raw) != 0) {
        fprintf(stderr, "servmon: failed to read Sample from Source %s\n", src.label);
        return 1;
    }
    core_compute(&core, &raw, 0, &v);
    render_sample_plain(stdout, src.label, &v);
    source_release(&src, &raw);
    return 0;
}
