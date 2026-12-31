# 0012: Elementary types and exact conversions

**Status:** Proposed
**Date:** 2026-12-30
**Specified in:** `spec/type-system.md` §2 and §4

## Context

Vendors differ on which numeric conversions happen silently. Silent rounding and
truncation are hard to see in a running machine.

## Decision

Type sizes are fixed on every target. A value converts automatically only if the
destination can hold every value of the source type exactly. `TIME` is a 64-bit
count of nanoseconds.

## Consequences

- No variable is ever rounded, truncated, or wrapped silently.
- `DINT` to `REAL` is an error, which will surprise Logix users, where it is
  automatic. It cannot be written at all until conversion functions exist, so
  those should come soon.
- Counters use `INT` for `PV` and `CV`, so they stop at 32767.
