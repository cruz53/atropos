# 0003: IEC 61131-3 element names

**Status:** Accepted; names corrected 2026-12-30
**Date:** 2026-07-23
**Specified in:** `spec/ladder.md` §4.4 (D3), `spec/language.md` §2.3

## Context

Vendor instruction mnemonics raise intellectual-property concerns and tie the
language to one vendor.

## Decision

Standard elements use IEC 61131-3 names. Vendor mnemonics are not part of the
language.

Corrected 2026-12-30: the first draft used `MOV` and the coil qualifiers `(L)` and
`(U)`, which are vendor names. They are now `MOVE`, `(S)`, and `(R)`.

## Consequences

- The vocabulary supports a later conformance effort.
- Translating vendor mnemonics on import remains possible as a separate tool.
