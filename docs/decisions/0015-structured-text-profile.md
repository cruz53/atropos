# 0015: Structured Text follows IEC

**Status:** Accepted
**Date:** 2026-12-30
**Specified in:** `spec/structured-text.md`, `spec/language.md` §3.4

## Context

ST is already a text language with a standard syntax that engineers know. The standard
leaves some behavior to each vendor, including overflow and evaluation order.

## Decision

Use IEC syntax unchanged where it is covered. Fix the behavior that IEC leaves open, so
that a program does the same thing on every target. Words reserved by ST are reserved in
every control language. Integer overflow is chosen for each project (0018).

## Consequences

- Existing ST should need few changes, mainly `&` to `AND` and `**` to `EXPT`.
- `AND` and `OR` stop early in ST but not in ladder.
- A tag cannot be named with an ST word such as `To` or `Do`, even in a ladder-only
  Program.
