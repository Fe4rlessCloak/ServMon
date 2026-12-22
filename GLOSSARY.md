# ServMon

ServMon continuously Samples system Metrics and reports Alerts when they cross thresholds. It exists to show whether a host is healthy over time, not merely busy at an instant.

## Language

**Sample**:
One timestamped collection of Metric readings taken at a single moment.
_Avoid_: Snapshot, reading

**Metric**:
A named utilization percentage describing one aspect of host health, such as CPU, memory, or disk.
_Avoid_: Stat, measurement

**Source**:
The platform-specific origin from which Samples are read.
_Avoid_: Collector, provider, backend

**Alert**:
A threshold state change for a Metric.
_Avoid_: Incident, notification

**Summary report**:
A periodic aggregate computed over a window of Samples.
_Avoid_: Hourly report, rollup

**Parity**:
Sameness of meaning of a Metric across Sources, not identical numeric values.
_Avoid_: Equivalence, replication
