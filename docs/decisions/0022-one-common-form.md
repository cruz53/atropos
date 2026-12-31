# 0022: Everything that runs a program uses one common form and one runtime

**Status:** Proposed
**Date:** 2026-12-30
**Specified in:** `spec/simulation.md`, `engine/src/ir.h`, `runtime/`

## Context

A program will run in two ways: in the simulator, and as generated C++ on a controller. If
each reads the source in its own way, they will disagree sooner or later, and a simulation
that is wrong in some corner is worse than none.

## Decision

- Each Program is first turned into one simple common form: stores, choices, loops, block
  calls, and typed calculations. Power flow, chart steps, and automatic conversions are all
  worked out there, once.
- The simulator runs that form directly. The C++ generator will write out the same form.
- Timers, counters, edge detection, and checked arithmetic are in `runtime/`. The simulator
  calls the same code that will be compiled into machine programs.
- A live drawing reads its power from the common form as well, so that it shows what
  really happened and not a second calculation.

## Consequences

- A rule about how something behaves is written in one place.
- The generated C++ can be tested by running both and comparing every variable.
- The runtime has to stay free of code from the GPL parts (0021).
- The simulator interprets, so it is much slower than generated code will be. That is
  enough for ordinary programs at ordinary scan rates.
