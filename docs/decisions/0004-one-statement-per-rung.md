# 0004: One statement per rung

**Status:** Accepted
**Date:** 2026-07-23
**Specified in:** `spec/ladder.md` §4.5 (D4)

## Context

Several statements under one rung name, separated only by semicolons, blur
diagnostics, review, and the one-rung-one-picture mapping.

## Decision

A `RUNG` contains exactly one statement and has a name. The `;` ends it.

## Consequences

- Diagnostics and cross-references can address every rung by name.
- Multi-step logic takes several named rungs.
- `MULTIRUNG` grouping and a short, name-optional form are noted for possible
  later use, not adopted.
