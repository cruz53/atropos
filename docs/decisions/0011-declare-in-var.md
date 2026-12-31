# 0011: Variables and instances are declared in VAR

**Status:** Accepted
**Date:** 2026-12-30
**Specified in:** `spec/type-system.md` §3

## Context

A rung such as `Timer1:TON(PT := T#3s)` could either create the timer or refer to
one declared elsewhere. If the rung creates it, a mistyped name silently makes a
second timer.

## Decision

Every variable and function block instance is declared in the Program's `VAR`
block. A rung that calls an instance restates its type, which must match.

## Consequences

- A misspelled tag or timer name is a compile error.
- All of a Program's data is listed in one place.
- A rung can be read, and drawn, without looking up the declaration.
- Changing a timer's type means editing the declaration and each call.
