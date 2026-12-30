# 0008: Reserved standard-element names

**Status:** Proposed
**Date:** 2026-12-30
**Specified in:** `spec/ladder.md` §4.8 (D8)

## Context

A set coil, `HeaterFault(S)`, and an action, `MOVE(a, b)`, have the same shape.
The earlier grammar could read a set or reset coil as either one.

## Decision

Standard action and boolean element names are reserved. Any other name is a
variable reference.

## Consequences

- The parser can classify an element without the symbol table.
- `S` and `R` stay available as variable and parameter names.
- Adding a standard element later can break source that already uses the name.
- Ladder cannot call user-defined Functions until this is revisited.

Alternative considered: put the qualifier first, as in `-> (S) HeaterFault`. This
is also unambiguous, but it changes the adopted format for no added capability.
