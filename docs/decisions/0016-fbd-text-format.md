# 0016: FBD text has one box per statement

**Status:** Proposed
**Date:** 2026-12-30
**Specified in:** `spec/function-block-diagram.md`

## Context

IEC defines FBD only as a drawing. A text form must be readable, give useful diffs, and
have one execution order that does not depend on position.

## Decision

Each statement is one box. Named wires join them, and a wire can be used only below the
line that creates it. Source order is execution order.

## Consequences

- Adding, removing, or changing a box changes one line.
- A mistyped wire name is an error, because `WIRE` must create it.
- Feedback is always visible as a variable or block output that is read before it is
  written.
- Wires between boxes need names, even when used once.
