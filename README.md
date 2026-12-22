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

Use a persistent Ubuntu VM for the primary Linux demo. Its `/proc`
includes the VM's processes and the toolchain persists between sessions.
These commands were exercised in an OrbStack VM (Ubuntu 24.04, arm64) on
2026-12-22; see the [OrbStack capture](docs/demo/linux-orbstack-once.txt)
and [test results](docs/testing/test-results.md#linux-source-issue-2).

In the VM, install the toolchain once from a root shell.

```sh
apt-get update -qq
DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends build-essential
```

From the repository root in the VM, as a regular user, rebuild for
Linux even if the shared directory contains a macOS binary.

```sh
make clean && make && make test
./servmon --once
./servmon --samples 3 --interval 0.2
./servmon                         # Ctrl-C to quit
```

## Linux — Docker fallback

In PowerShell at the repository root, with Docker Desktop running Linux
containers, start a named Ubuntu container and install the compiler once.
The bind mount keeps edits, build products and logs in this checkout.

```powershell
docker run -d --name servmon-issue2 --mount "type=bind,src=$PWD,dst=/work" -w /work ubuntu:24.04 sleep infinity
docker exec servmon-issue2 bash -ec 'apt-get update -qq && DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends build-essential > /tmp/install.log && gcc --version'
```

While that container is running, repeat these commands after edits.

```powershell
docker exec servmon-issue2 bash -ec 'make clean && make && make test'
docker exec servmon-issue2 ./servmon --once
docker exec servmon-issue2 ./servmon --samples 3 --interval 0.2
docker exec -it servmon-issue2 ./servmon   # Ctrl-C to quit
```

After the session, remove the temporary container with
`docker rm -f servmon-issue2`. This leaves the checkout intact.

Expect `ServMon -- Source: Linux (/proc)`, CPU `--` on the first Sample,
then numeric CPU percentages. Container `/proc` reflects the container
environment. The process list can be short, system counters can cover
the Docker VM, and disk usage describes the container's `/`. Treat these
values as illustrative. See the [Docker capture](docs/demo/linux-docker-once.txt),
[Linux input fields](docs/design/system-design.md#linux-source-inputs)
and [test results](docs/testing/test-results.md#linux-source-issue-2).
