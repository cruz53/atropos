# 0005: Compiler implemented in C++

**Status:** Accepted
**Date:** 2026-07-23
**Specified in:** `spec/ladder.md` §8 (D5)

## Context

A prototype in another language would allow faster iteration, but would have to
be rewritten. The maintainer's C++ is still developing, and a rewrite would make
the production code harder for the maintainer to own.

## Decision

The compiler is written in C++ from the start, and that code is kept for
production.

## Consequences

- Early iteration is slower while the semantics are still changing.
- The eight canonical rungs in `spec/ladder.md` are the fixed target and seed
  the conformance tests.
