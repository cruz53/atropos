# 0010: Lexical rules

**Status:** Proposed
**Date:** 2026-12-30
**Specified in:** `spec/language.md` §3.4

## Context

The first parser needs exact rules for names, numbers, times, and comments. The
specification used all four in examples without defining them.

## Decision

Names, keywords, and standard element names are not case-sensitive. Comments are
`// line` and `(* enclosed *)`. Times list their units largest first, with a
fraction allowed only on the last. The full rules are in `spec/language.md`.

## Consequences

- Case handling follows IEC 61131-3 and matches what PLC programmers expect. Two
  tags that differ only in case are a duplicate, not two variables.
- Two details still need checking against the standard: whether enclosed comments
  should nest (here they do not), and whether repeated or trailing underscores in
  names should be rejected (here they are allowed).
- Comments are discarded by the compiler. Whether a rung comment becomes metadata
  that survives into the graphical view is still open.
- Based integers such as `16#FF`, digit separators such as `1_000`, and the long
  form `TIME#3s` are not accepted yet.
