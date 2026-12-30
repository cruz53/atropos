# 0002: Power-flow binding in ladder expressions

**Status:** Accepted
**Date:** 2026-07-23
**Specified in:** `spec/ladder.md` §4.1 (D2), `spec/language.md` §2.6

## Context

With conventional precedence, a trailing `& !Fault` attaches only to the last
parallel branch, even when the layout suggests it guards the whole rung. That is
a wrong-motor-starts class of bug.

## Decision

Ladder expressions have no operator precedence. They are read strictly left to
right, and each operator applies to everything built so far.

## Consequences

- A trailing series contact guards the whole structure before it.
- A parallel branch with more than one element must be parenthesized.
- Ladder and Structured Text bind differently, so their operators are kept
  separate: `& | !` in ladder, `AND OR NOT` in Structured Text.
