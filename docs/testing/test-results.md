# ServMon — Test Results

## Linux Source (Issue #2)

Tested on 2026-12-22 in Docker (Ubuntu 24.04, repository bind-mounted
at `/work`) and in an OrbStack VM (Ubuntu 24.04.5 LTS, arm64, host
`servmon`), both with GCC 13.3.0, and re-checked with a fresh macOS run
for Parity. See the [build and run commands](../../README.md#linux--docker-fallback).

| Case | Observed result |
|---|---|
| Clean build and `make test` | PASS in both Linux environments. 47 Linux Source checks, 86 shared core checks (133 total), 0 failures and `smoke: PASS`. |
| Aggregate CPU and memory fixtures | PASS. All eight counters, including a value above 32 bits, matched. Guest and per-CPU fields were ignored. Reordered memory fields and zero available memory worked. Memory values are returned raw — including `available > total` and `total == 0`, which the shared core guards — with no Source-side validity filtering. |
| Invalid or absent inputs | PASS. Truncated, negative and overflowing counters, missing keys and wrong units left the affected Metric unavailable. A subsequent valid Sample recovered. |
| PID fixtures | PASS. The status name survived spaces and a misleading command in stat. 75 ticks at 100 Hz gave 750000000 ns. 17 kB RSS gave 17408 bytes. Nonnumeric entries were ignored. |
| Vanishing process | PASS. A listed PID with no status file was skipped. Restoring status returned both processes. A FIFO synchronized removal of one PID directory while its stat was open. Only the surviving PID remained. |
| Malformed processes | PASS. A terminal escape in a name became `?`. Negative RSS, missing status and truncated stat were skipped without losing system CPU. |
| Fixture safety | PASS. The 47 checks also ran as the unprivileged user `nobody` and separately with AddressSanitizer and UndefinedBehaviorSanitizer enabled. |
| Root disk | PASS. Block count and size matched `statvfs("/")`. Disk stayed available even with the fixture root removed. |
| [Real Docker --once](../demo/linux-docker-once.txt) | PASS. Plain Linux header, CPU `--`, Memory 23.0%, Disk 0.2%, two visible processes, exit 0. |
| `./servmon --samples 3 --interval 0.2` | PASS. Three plain Samples, CPU and continuing process CPU numeric after the first, partial Summary report, exit 0. |
| Interactive `./servmon` | PASS. In-place redraw, Ctrl-C, partial report with 22 memory and disk Samples and 21 CPU values, exit 0. |
| [Real OrbStack VM --once](../demo/linux-orbstack-once.txt) | PASS. Plain Linux header (`Linux (/proc)`), CPU `--`, Memory and Disk percentages with states, VM process rows, exit 0. |
| OrbStack `./servmon --samples 3 --interval 0.2` | PASS. Three plain Samples, CPU and continuing process CPU numeric after the first, partial Summary report, exit 0. |

**Parity** with macOS holds for the Source header, host and time,
CPU/Memory/Disk order and state labels, and PID/name/CPU/memory columns.
Both show `--` for CPU before a predecessor exists. Values and visible
process counts vary by environment. Verified against a fresh macOS run
on 2026-12-22 (86 core checks, `smoke: PASS`, header
`macOS (sysctl/Mach)`, CPU `--`, Memory/Disk percentages, process rows)
compared for meaning with the [OrbStack capture](../demo/linux-orbstack-once.txt)
and the [existing macOS capture](../demo/01-once.txt) — not for equal numbers.

## Shared core and macOS Source (Spec #1)

Method: `make test` from a clean build — fake-Source unit tests at the
Source seam (`tests/test_core.c`, asserts externally visible
percentages, Alerts, log lines, Summary aggregates) plus binary smoke
tests (`tests/smoke.sh`: `--once`, `--samples`, signals, piped output).
All cases below **PASS** on spec-1-integration (ticket #8 close plus
the code-review fix pass). Edge cases are marked †.

## Unit tests (fake Source, scripted raw readings)

| # | Ticket | Case | Expected | Result |
|---|---|---|---|---|
| 1 † | #3 | First Sample CPU (no predecessor) | displays `--` (`has_cpu` false) | PASS |
| 2 | #3 | Memory % from raw totals 1000/250 avail | 75.0% | PASS |
| 3 | #3 | Disk % used/(used+avail) = 800/(800+700) | 53.3% | PASS |
| 4 | #3 | CPU % busy-delta/total-delta = 150/1000 | 15.0% | PASS |
| 5 † | #4 | Mid-loop CPU Source failure, then recovery | `--` for that Sample only; next Sample deltas against last good (20.0%) | PASS |
| 6 | #5 | Alert sequence 85→86→79→91→89→85→79→77→79→95→50, warn 80/crit 90 | events only on transitions incl. hysteresis bands and direct OK↔CRIT; `--` never Alerts | PASS |
| 7 | #5 | Event log shape (2 Alerts) | exactly 2 lines, `[<ISO-8601>] [WARN] cpu=87.3% threshold=80%` form | PASS |
| 8 | #6 | Summary aggregation over scripted Samples | avg/peak/count exact; `--` Samples not counted; over-warn % correct | PASS |
| 9 | #6 | Summary file + window reset | report labelled `(partial)`; aggregates reset after flush | PASS |
| 10 | #7 | Per-process CPU: first-seen, then deltas (2 s wall) | first-seen `--`; beta 50% ranked above alpha 20%; memory % = resident/total | PASS |
| 11 † | #7 | Process vanishes + ranking re-sorts | vanished pid absent (no stale row); gamma (50%) overtakes alpha (0%) | PASS |

Total: 86 individual checks, 0 failures (incl. the end-to-end seam
case below, added by code review).

## Binary smoke tests (real macOS Source)

| # | Ticket | Case | Expected | Result |
|---|---|---|---|---|
| 12 | #3 | `./servmon --once` | header names `macOS (sysctl/Mach)`; CPU `--`; real Memory/Disk % | PASS |
| 13 | #3 | `--once` piped to file | no ANSI escape sequences | PASS |
| 14 | #3 | `--interval -1`, `--cpu-warn 95 --cpu-crit 90` | usage on stderr, exit 2 | PASS |
| 15 | #4 | `--samples 3 --interval 0.2` | exactly 3 Samples; CPU numeric from 2nd; plain when piped | PASS |
| 16 | #4 | SIGINT during loop | clean exit 0 | PASS |
| 17 | #5 | `--once --mem-warn 5 --mem-crit 10` | `[CRIT]` state text; one `[CRIT] memory=… threshold=10%` log line | PASS |
| 18 | #5 | Unopenable `--log-dir` | fatal, exit 1 before sampling | PASS |
| 19 | #5 | 3-Sample loop above warn | exactly one CRIT log line (no repeats in same state) | PASS |
| 20 | #6 | `--samples 4 --summary-interval 60` | partial Summary report on finish; header countdown; terminal notice | PASS |
| 21 | #6 | `--samples 6 --interval 0.3 --summary-interval 1` | full-window report then labelled partial; no double-counting | PASS |
| 22 | #7 | `--once` / `--once --top-n 2` | Top processes table with `--` CPU; exactly 2 rows with `--top-n 2` | PASS |
| 23 | #7 | Source grep | no `kill(`/renice/ptrace anywhere in `src/` (view-only) | PASS |
| 24 † | #4/#7 | TTY check via pty (`script`) | ANSI redraw `ESC[H ESC[2J` in place; WARN yellow / CRIT red; per-process CPU numeric from 2nd Sample | PASS (manual) |

| 25 | review | End-to-end at the Source seam: scripted raw → percentages → Alerts → real log file + Summary aggregates from the same computed Metrics | `[WARN] cpu=15.0%`, `[OK] cpu=0.0%`, `[WARN] memory=85.0%` lines; summary cpu avg 7.5, memory avg 78.3 | PASS |
| 26 | review | `--cpu-warn nan`, `--interval nan` | exit 2 (NaN slips past range comparisons) | PASS |
| 27 | review | Nested missing `--log-dir a/b/c` | created (mkdir -p), log written inside | PASS |
| 28 | review | Loop footer | `Press Ctrl-C to quit.` present in loop mode | PASS |
| 29 | review | Same-second run filenames / undocumented `-h` | per-run files differ (pid suffix); `-h` exits 2 | PASS |

Requirements check: ≥5 test cases (28 automated + 1 manual) and ≥2
edge cases (#1 first-Sample-no-delta, #5 mid-loop failure,
#11 vanishing process) — met.
