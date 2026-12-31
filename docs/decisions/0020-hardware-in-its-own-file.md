# 0020: Hardware and I/O are described in a hardware file

**Status:** Accepted
**Date:** 2026-12-30
**Specified in:** `spec/hardware.md`

## Context

Programs have to be connected to real inputs and outputs, on several kinds of controller.
IEC 61131-3 lets a variable carry an address, such as `AT %IX0.0`. That ties the Program
to one panel, and addresses mean something different for each vendor.

## Decision

Programs contain no addresses. A text file with the extension `.hardware` names the
controller, sets up its network, modules, and devices, says which Programs run and how
often, and links each input and output to a variable.

Inputs of a device that fails keep their last value, and every device has status bits. The
application writes a starting file for each controller, with its I/O links as comments.

## Consequences

- One Program runs on every target, including a simulator.
- The wiring is in one place and can be reviewed against the electrical drawings.
- Adding an input means changing two files: a declaration and an assignment.
- A kept value looks like a good one, so Programs have to check the status bits.
