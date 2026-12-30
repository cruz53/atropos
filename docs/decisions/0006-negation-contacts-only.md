# 0006: Negation applies to contacts only

**Status:** Accepted
**Date:** 2026-12-30
**Specified in:** `spec/ladder.md` §4.7 (D6)

## Context

The earlier grammar allowed `!` before any term, including a group. A contact
inverts one variable, so `!(A | B)` has no direct drawing. That conflicts with
one canonical picture per rung.

## Decision

`!` may precede only a variable reference. `Var` is the normally-open contact
and `!Var` is the normally-closed contact.

## Consequences

- "Neither A nor B" is written `!A & !B`: normally-closed contacts in series.
- "Not both A and B" is written `!A | !B`: normally-closed contacts in parallel.
- The compiler should show the equivalent form when it rejects a negated group.

Alternatives considered:

- Let the renderer convert negated groups to contacts. Rejected: the picture
  would no longer match the source.
- Add a power-inverting element, as some vendors do with a `NOT` box. Not
  adopted, but it could be added later without breaking existing source.
