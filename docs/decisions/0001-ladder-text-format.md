# 0001: Canonical ladder text format

**Status:** Accepted
**Date:** 2026-07-23
**Specified in:** `spec/ladder.md` §1–§3 (D1)

## Context

A rung is a two-dimensional structure and text is one-dimensional.
Serializing the layout gives files that cannot be read or diffed. Borrowing an
instruction list or a pure boolean language either hides the structure or
cannot express timers, one-shots, and moves in-rung.

## Decision

Contact logic is written as an expression. Stateful, non-boolean, and output
elements use element syntax. The two are joined by `->`. Source holds topology
only, never layout.

## Consequences

- Each rung has one canonical drawing, derived from the parsed source.
- There are no layout diffs, and no way to preserve hand-placed layout.
- The instruction-stream, pure-expression, and fully structural candidates were
  rejected.
