# ServMon — Real-Time Linux Server Health Monitor

ServMon continuously Samples system Metrics (CPU, memory, disk on `/`,
top processes) and records an Alert whenever a Metric crosses its
threshold — with a timestamped event log and periodic Summary reports —
instead of only showing what is busy at an instant.

The shared core computes every percentage from raw cumulative values
returned by a platform **Source** (see `docs/adr/0001-linux-first-platform-source.md`
and `GLOSSARY.md`). The Linux (`/proc`) Source is canonical; the macOS
Source provides Parity for demonstration on macOS: Metric *meaning* is
the same on every Source, numeric values are not identical because the
operating systems' accounting counters differ.

## macOS (demonstration build)

Requirements: macOS with Xcode Command Line Tools (`clang` and `make`).

```sh
make                                # builds ./servmon
./servmon --once                    # one Sample, plain text (demo screenshot 1)
./servmon                           # continuous dashboard; Ctrl-C quits cleanly
./servmon --once --mem-warn 5 --mem-crit 10   # forced CRIT Alert + event log (screenshot 2)
./servmon --samples 6 --interval 1 --summary-interval 5   # Summary report demo (screenshot 3)
make test                           # fake-Source unit tests + binary smoke tests
```

Notes:

- In loop mode the dashboard redraws in place on a terminal (yellow =
  warn, red = critical); when piped, output is plain text.
- The first Sample shows CPU as `--` (no predecessor to delta against).
- Each run appends Alerts to `logs/servmon-<start time>.log` and Summary
  reports to `logs/servmon-summary-<start time>.txt`; both directories
  are created automatically. `--log-dir DIR` changes the location.
- Thresholds are flag-configurable (`--cpu-warn`, `--cpu-crit`,
  `--mem-warn`, `--mem-crit`, `--disk-warn`, `--disk-crit`); defaults are
  CPU 80/90, memory 80/90, disk 85/95, with 2-point hysteresis.
- Ctrl-C (`SIGINT`) or `SIGTERM` stops cleanly (exit 0) and flushes a
  partial Summary report for the unfinished window.

Demo captures from real runs are in `docs/demo/` (text plus rendered
terminal images); test cases and results are in
`docs/testing/test-results.md`; design documents are in `docs/design/`.

## Linux — OrbStack VM

<!-- Instructions owned by Issue #2 (Linux Source). Reserved heading. -->

## Linux — Docker fallback

<!-- Instructions owned by Issue #2 (Linux Source). Reserved heading. -->
