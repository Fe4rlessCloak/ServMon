# ServMon — System Design

## 1. Purpose

ServMon is a real-time server health monitor: it repeatedly takes a
**Sample** of system **Metrics** (CPU, memory, disk utilization
percentages, plus top processes by CPU), raises an **Alert** when a
Metric crosses a warn/critical threshold, records Alerts in a
timestamped event log, and periodically writes a **Summary report**
(average, peak, Sample count, % of Samples at or above warn) per
Metric. It is a watchdog/monitor, not a task manager: processes are
listed view-only and are never signalled, reniced, or killed.

The brief is defined around Linux `/proc`, so the design is
Linux-first (ADR-0001). The shared core is platform-independent; only
the **Source** — the platform origin from which Samples are read —
differs per operating system. The macOS Source exists so the same
behaviour can be demonstrated live on a MacBook, with **Parity**: a
Metric means the same thing on every Source (e.g. CPU % is always
busy-time delta over total-time delta between Samples), while numeric
values are never identical because the OS accounting behind the raw
counters differs.

## 2. Architecture

One C11 binary per platform, built by the `Makefile`, which selects
exactly one Source implementation per target OS (Linux or macOS).
Colour uses ANSI escapes only — no curses dependency (ADR-0001).

| Module (as built) | Responsibility |
|---|---|
| `src/main.c` | Sampling loop, signal handling, wiring: read → compute → Alert → log → aggregate → render |
| `src/config.c` | CLI flags and validation (warn < crit, 0–100, positive intervals); invalid input exits 2 with usage |
| `src/source.h` + `src/source_macos.c` | The Source contract and the macOS Source (Mach CPU ticks, `sysctl`/`vm_statistics64` memory, `statfs` disk, `libproc` processes); returns raw cumulative values only |
| `src/source_linux.c` | Linux Source for CPU, memory, process counters and root disk blocks |
| `src/core.c` | All percentage mathematics, exactly once: CPU/memory/disk deltas and ratios, per-process CPU % (delta ÷ wall-clock interval) and memory %, ranking |
| `src/alert.c` | Threshold state machines with 2-point hysteresis; an Alert event is emitted only on state change |
| `src/eventlog.c` | Timestamped event log file, one line per Alert state change |
| `src/summary.c` | Per-window aggregates and the separate summary file; partial-window flush on shutdown |
| `src/render.c` | Dashboard (header with Source label/host/time/next-summary countdown, Metric lines with state, top-processes table, last-Alert footer); ANSI redraw on TTY, plain text when piped |

See `architecture.mmd` / `architecture.png`.

## 3. Data flow

Each loop iteration (default every 2 s): the Source fills a raw Sample
(cumulative CPU tick counters by category, memory total/available,
disk total/free/avail blocks for `/`, per-process cumulative CPU time
+ resident bytes). The core converts two consecutive raw Samples into
percentages. The Alert engine evaluates each available Metric;
transitions only are logged. Named Metrics feed the Summary
aggregator for the current window. The renderer prints the dashboard.
`--once` is exactly one iteration in plain text; `--samples N` stops
after N iterations.

See `data-flow.mmd` / `data-flow.png`.

### Linux Source inputs

| Input | Fields returned to the core |
|---|---|
| `/proc/stat` | First `cpu` line across all CPUs. User and nice count normal and low-priority user time, system counts kernel time, idle and iowait count idle time and I/O waits, irq and softirq count interrupt handling, and steal counts time withheld by the hypervisor. Guest time is already included in user and nice. |
| `/proc/meminfo` | `MemTotal` (usable RAM) and `MemAvailable` (estimated RAM available without swapping), converted from kB to bytes by multiplying by 1024. |
| `statvfs("/")` | `f_blocks` total, `f_bfree` free including reserved blocks, `f_bavail` available to ordinary users, and `f_frsize` bytes per block. Procfs does not give root filesystem capacity. |
| `/proc/<pid>/stat` | After the parenthesized command, locate fields 14 and 15 (`utime` and `stime`). Convert their cumulative sum from ticks to nanoseconds using `sysconf(_SC_CLK_TCK)`. |
| `/proc/<pid>/status` | `Name` supplies the display name within kernel and Source length limits. `VmRSS` gives resident memory in kB, converted to bytes. |

The Source scans numeric PID directories and skips incomplete or vanished
entries. Each Sample owns its process array until `source_release`.
Tests pass a temporary directory to `source_linux`. Only procfs inputs
change, so disk always describes `/`.

## 4. Metric formulas (core-owned)

- **CPU %** = (busy-tick delta) ÷ (total-tick delta) × 100 between
  consecutive Samples. Busy excludes idle and iowait.
- **Memory %** = (total − available) ÷ total × 100. On macOS "used" is
  active + wired + compressor pages; on Linux it is total −
  `MemAvailable` — same meaning, platform accounting.
- **Disk %** = used ÷ (used + available) × 100 on `/`, matching
  `df`-style percentage.
- **Process CPU %** = (cumulative CPU-time delta) ÷ (wall-clock Sample
  interval) × 100; a first-seen process shows `--`.
- Any Metric with no predecessor Sample, or whose Source value failed this
  Sample, displays `--` and never Alerts.

## 5. Alerts, logging, Summary reports

Defaults: CPU 80/90, memory 80/90, disk 85/95 (warn/critical), all
flag-configurable. States are OK/WARN/CRIT with 2-point hysteresis
(warn entered at ≥80 clears below 78; analogously for critical), so a
flapping value produces one Alert, not a stream. Per-process values
are displayed but never Alerted on. An Alert's only effects are
dashboard colour/state text and one log line, e.g.
`[2026-12-23T10:00:00] [WARN] cpu=87.3% threshold=80%`, in
`logs/servmon-<start>.log` (directory created if missing; failure to
open at startup is fatal, exit 1).

Every `--summary-interval` seconds (default 3600) a Summary report is
appended to `logs/servmon-summary-<start>.txt`:

```
Summary report [2026-12-22 20:35:17 to 2026-12-22 20:35:19]
CPU      avg= 18.5% peak= 20.9% samples=4 over-warn=0.0%
```

On `SIGINT`/`SIGTERM` or early `--samples` finish, the unfinished
window is flushed and labelled `(partial)`.

## 6. Error and signal behaviour

`SIGINT`/`SIGTERM` set a stop flag checked by the loop: partial
Summary report flushed, logs closed, exit 0. A Metric whose Source value
fails mid-loop displays `--` for that Sample and sampling continues;
a process vanishing mid-scan is skipped silently. Invalid CLI input
is rejected before sampling (exit 2).

## 7. Testing

Tests sit at the Source seam: a fake Source feeds scripted raw
readings through the real core/Alert/Summary code, plus thin
acceptance smoke tests of the compiled binary (`--once`, `--samples`,
signals, piped output). See `docs/testing/test-results.md`.

## 8. Trade-offs and limitations

- Raw-up/percentages-in-core costs an interface to design, but buys
  one formula set and a testable seam; the alternative (each Source
  computing its own percentages) drifts.
- ANSI redraw is simpler and portable vs ncurses, at the cost of a
  less capable full-screen UI.
- Parity is conceptual: never compare macOS and Linux numbers
  directly; both mean "busy fraction over the Sample interval".
- Container `/proc` (Docker fallback, Issue #2) reflects the container
  environment, so Linux container numbers are illustrative.
