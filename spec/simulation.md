# Atropos Simulation Specification

**Document status:** Working draft

## 1. Scope

This document says what happens when a project runs in the application instead of on a
controller. The aim is that a program behaves the same in both places. Section 6 says what
a simulation cannot show.

## 2. What Runs

* Started from a hardware file: every Program that its `TASK` runs, in that order and at
  that rate, with the I/O links in between.
* Started from a program file: the Programs in that file, in source order, every 10 ms. No
  I/O is linked, so every variable that nothing writes can be set by hand.

A project with errors does not start.

## 3. Time

A scan always counts as exactly one period, however long the computer takes. The same
inputs on the same scans therefore give the same result every time. If the computer cannot
keep up, simulated time runs slower than the clock.

The simulation can be paused and moved forward one scan at a time.

## 4. Changing Values

| | Lasts until |
|---|---|
| Set an input channel, such as `Local.I1` | It is set again |
| Set a variable | A Program or an input link writes it, perhaps on the next scan |
| Force a variable | It is released |

A forced variable ignores every write: from Programs, from input links, and from function
blocks. Values can be forced only in the simulator. Forcing on a real controller needs its
own rules, because it can move a machine.

`Name.OK` of a module or device can be turned off, to see what the Programs do when it
fails. `NO_REPLY` and `FAULT` follow it, and its inputs behave as in `hardware.md` §5.2.

## 5. Faults

| What happened | Result |
|---|---|
| A whole number passed the end of its type | As set for the project (`project-settings.md` §3) |
| A whole number was divided by 0 | Everything stops |
| A calculation with `REAL` gives infinity or no number | Recorded, and the Programs go on |
| A scan does not end | Everything stops. The limit is a number of steps, not a time. |

When everything stops, the scan ends at the statement that caused it. Outputs turn off or
take their `ELSE` values. Variables keep their values so that they can be looked at. Every
fault gives the Program and the line. One that is only recorded is reported once for each
place, not on every scan.

## 6. What It Cannot Show

* How long a scan takes on the real controller, and whether its watchdog would trip
* Delays and lost messages on a network. A device answers on every scan or not at all.
* Reading devices at their own rate. `EVERY` and `TIMEOUT` of a `DEVICE` have no effect.
* The machine. Nothing moves unless someone changes the inputs.
* Wiring, noise, and the resolution of analog signals

Passing a simulation is not proof that a machine is safe to start.
