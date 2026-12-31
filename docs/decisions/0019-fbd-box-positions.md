# 0019: FBD box positions are kept outside the source

**Status:** Proposed
**Date:** 2026-12-30
**Specified in:** `spec/function-block-diagram.md` §5.1, `spec/language.md` §12

## Context

Automatic placement will not always give the clearest drawing, so users need to move
boxes. Positions in the source would bring back what the project set out to avoid:
layout noise in diffs, and text that people cannot write by hand.

## Decision

Keep positions in an optional file next to the source, `Name.atp.layout`. It lists only the
boxes that were moved. The compiler never reads it.

This relaxes the earlier rule that no layout is stored anywhere. The source still contains
none.

## Consequences

- Moving a box cannot change the program, and does not change the source file.
- Deleting the file is always safe.
- Boxes are found by name, so a renamed box goes back to automatic placement.
- The file can be committed, so that everyone sees the same drawing, or ignored.
- Ladder and SFC are still drawn only from the source.
