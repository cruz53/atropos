# 0021: GPL for the tools, Apache 2.0 for what goes into a machine

**Status:** Accepted
**Date:** 2026-12-30
**Specified in:** `LICENSE`, `runtime/LICENSE`, `README.md`

## Context

The whole repository was under GPL 3. The runtime becomes part of every program that
Atropos builds. Under the GPL, giving that program to a customer could mean having to offer
its source under the GPL as well. Machine builders cannot accept that, and the project has
always promised that applications belong to their authors.

All of the code so far was written by one author, so the terms can still be changed
without asking anyone else.

## Decision

- The compiler, the application, and everything else stay under GPL 3. Improvements to the
  tools stay open.
- Everything in `runtime/` is under Apache 2.0. It is the only Atropos code that ends up
  in a user's program.
- What the tools produce from a user's files, including generated code and hardware
  templates, belongs to that user. The project claims nothing in it.

Apache 2.0 was chosen over MIT because it also grants the use of contributors' patents.

## Consequences

- A machine builder can sell a machine without publishing its program.
- Another company can use the runtime in a closed product, but not the compiler or the
  application.
- Code must not be copied from the GPL parts into `runtime/`.
- Contributions to `runtime/` have to be offered under Apache 2.0.
- Going from GPL to a freer license later stays possible for as long as every author
  agrees. The other direction does not work for copies that are already out.
