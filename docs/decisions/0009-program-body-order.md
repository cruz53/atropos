# 0009: Program bodies run in source order

**Status:** Proposed
**Date:** 2026-12-30
**Specified in:** `spec/language.md` §5.3, `spec/execution-model.md` §6.2 and §8.2

## Context

The drafts said both that a Program executes its bodies in order and that a
routine runs only when invoked. They did not say which rule applied to the named
bodies in the published examples, which contain no calls.

## Decision

All control language bodies placed directly in a Program execute once per
invocation, in source order, with no call. A routine is a separate, callable
construct whose syntax is not yet defined.

## Consequences

- The existing examples are valid as written.
- Moving a body within a Program changes execution order, and shows as a diff.
- There is no conditional subroutine call until routine syntax is defined.

Alternative considered: one entry body that calls all the others. This gives
conditional calls immediately, but it needs call syntax in every control language
first.
