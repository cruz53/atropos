# 0024: Generated C++ runs on the microcontroller of the UNO Q, as a sketch

**Status:** Proposed
**Date:** 2026-12-30
**Specified in:** `spec/code-generation.md`

## Context

The UNO Q has a Linux processor and a microcontroller. The microcontroller owns the pins.
Arduino's tools build a sketch for it, on top of Zephyr.

## Decision

- The scan and the I/O run on the microcontroller. Linux takes no part in them.
- The compiler writes a normal Arduino sketch, and Arduino's own tools build and load it.
  Atropos does not have to ship a compiler or know how to flash the board.
- The sketch starts with the power instead of waiting for Linux.
- Digital inputs use the pull-down resistor, so that an open wire reads as FALSE, as on a
  PLC.
- There are no C++ exceptions. Every statement that can fail is followed by a check.
- Names from the source get a `_` at the end, so that they cannot clash with C++ or with
  the macros of the board.

## Consequences

- Nothing on the Linux side can delay a scan.
- The board's tools have to be installed, including its `Arduino_RouterBridge` library. No
  sketch for this board builds without it.
- The pull-down resistor means that the pins must not see 5 V.
- Network devices need a second part on the Linux side, which does not exist yet.
- The same generator serves the next controller. Only the part for the pins is new.
