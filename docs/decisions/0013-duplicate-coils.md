# 0013: Duplicate coils warn

**Status:** Proposed
**Date:** 2026-12-30
**Specified in:** `spec/ladder.md` §4.3

## Context

Driving one variable from two rungs is usually a mistake, but it is legal on most
PLCs and is sometimes intended.

## Decision

The last coil to execute wins. The compiler warns when a variable has more than one
coil and at least one of them is a normal coil.

## Consequences

- Set and reset pairs do not warn.
- Writes made by `MOVE` are not counted.
- There is no way to accept one duplicate and silence its warning yet.
