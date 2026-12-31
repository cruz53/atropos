# 0017: SFC text and scan behavior

**Status:** Accepted
**Date:** 2026-12-30
**Specified in:** `spec/sequential-function-chart.md`

## Context

IEC has a text form for SFC, but leaves scan details open to interpretation, and vendors
differ. Differences in transition order and in what happens when a step ends cause real
faults on machines.

## Decision

Keep the IEC concepts and write outputs and conditions the way Atropos ladder does.
Define the scan as six fixed steps. The first TRUE transition in source order wins, each
step lasts at least one scan, and actions do not get an extra scan when their step ends.

`RESET WHEN` returns a chart to its initial step and leaves variables set with `(S)`
alone. `CLEAR WHEN` does the same and also turns those variables off.
`HOLD WHEN` pauses a chart where it is, with its plain outputs off.

## Consequences

- A chart behaves the same on every target.
- Changing the order of two transitions from one step changes behavior, and shows as a
  diff.
- Actions with timers or coils need an `EXIT` action if they must be cleaned up.
