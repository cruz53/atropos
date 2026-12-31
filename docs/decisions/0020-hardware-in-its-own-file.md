# 0020: Hardware and I/O are described in a controller file

**Status:** Proposed
**Date:** 2026-12-30
**Specified in:** `spec/hardware.md`

## Context

Programs have to be connected to real inputs and outputs, on several kinds of controller.
IEC 61131-3 lets a variable carry an address, such as `AT %IX0.0`. That ties the Program
to one panel, and addresses mean something different for each vendor.

## Decision

Programs contain no addresses. A controller file names the hardware, says which Programs
run and how often, and assigns each input and output to a variable. IO-Link devices are
reached through an external master.

## Consequences

- One Program runs on every target, including a simulator.
- The wiring is in one place and can be reviewed against the electrical drawings.
- Adding an input means changing two files: a declaration and an assignment.
- Atropos needs no IO-Link master software and none of its licenses.
