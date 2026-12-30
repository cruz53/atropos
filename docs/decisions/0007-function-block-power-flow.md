# 0007: Power flow through function blocks

**Status:** Accepted
**Date:** 2026-12-30
**Specified in:** `spec/ladder.md` §4.6 (D7)

## Context

The earlier draft said a function block passes on its `Q`. `SR` and `RS` have
`Q1`, and `CTUD` has two count inputs and two outputs. The draft also did not say
what drives a block that sits in a parallel branch.

## Decision

Each standard block type has one power input pin and one power output pin,
listed in `spec/ladder.md`. Every position in a rung has a defined power input. A
parallel branch receives the power input of the expression that contains it.

## Consequences

- `CTUD` counts up on rung power. `CD` is a parameter, and `QD` is read through
  the instance.
- A block's output is not ANDed with its power input, so `TOF` works as expected.
- A block placed alone in a top-level parallel branch is always energized. The
  compiler should warn about it.
- Power pins for user-defined Function Blocks remain open.
