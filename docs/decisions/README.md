# Design Decisions

One file per significant decision: what was decided, why, and what it costs.

| No. | Decision | Status | Date |
|---|---|---|---|
| [0001](0001-ladder-text-format.md) | Canonical ladder text format | Accepted | 2026-07-23 |
| [0002](0002-power-flow-binding.md) | Power-flow binding in ladder expressions | Accepted | 2026-07-23 |
| [0003](0003-iec-element-names.md) | IEC 61131-3 element names | Accepted; names corrected 2026-12-30 | 2026-07-23 |
| [0004](0004-one-statement-per-rung.md) | One statement per rung | Accepted | 2026-07-23 |
| [0005](0005-cpp-compiler.md) | Compiler implemented in C++ | Accepted | 2026-07-23 |
| [0006](0006-negation-contacts-only.md) | Negation applies to contacts only | Accepted | 2026-12-30 |
| [0007](0007-function-block-power-flow.md) | Power flow through function blocks | Accepted | 2026-12-30 |
| [0008](0008-reserved-element-names.md) | Reserved standard-element names | Accepted | 2026-12-30 |
| [0009](0009-program-body-order.md) | Program bodies run in source order | Accepted | 2026-12-30 |
| [0010](0010-lexical-rules.md) | Lexical rules | Proposed | 2026-12-30 |
| [0011](0011-declare-in-var.md) | Variables and instances are declared in VAR | Accepted | 2026-12-30 |
| [0012](0012-types-and-conversions.md) | Elementary types and exact conversions | Proposed | 2026-12-30 |
| [0013](0013-duplicate-coils.md) | Duplicate coils warn | Proposed | 2026-12-30 |
| [0014](0014-desktop-application.md) | Desktop application built with wxWidgets | Proposed | 2026-12-30 |
| [0015](0015-structured-text-profile.md) | Structured Text follows IEC | Accepted | 2026-12-30 |
| [0016](0016-fbd-text-format.md) | FBD text has one box per statement | Accepted | 2026-12-30 |
| [0017](0017-sfc-text-format.md) | SFC text and scan behavior | Accepted | 2026-12-30 |
| [0018](0018-project-settings.md) | Project settings are kept in a text file | Proposed | 2026-12-30 |
| [0019](0019-fbd-box-positions.md) | FBD box positions are kept outside the source | Proposed | 2026-12-30 |
| [0020](0020-hardware-in-its-own-file.md) | Hardware and I/O are described in a hardware file | Accepted | 2026-12-30 |
| [0021](0021-licenses.md) | GPL for the tools, Apache 2.0 for what goes into a machine | Accepted | 2026-12-30 |
| [0022](0022-one-common-form.md) | One common form and one runtime for everything that runs a program | Proposed | 2026-12-30 |
| [0023](0023-modules-by-part-number.md) | I/O modules by part number, device files from the user | Proposed | 2026-12-30 |
| [0024](0024-generated-code-for-uno-q.md) | Generated C++ runs on the microcontroller of the UNO Q, as a sketch | Proposed | 2026-12-30 |

**Status values:** *Proposed* (reflected in the specification, awaiting
maintainer acceptance), *Accepted*, *Superseded by NNNN*.

To add a decision, take the next number, copy the headings of an existing record,
and add a row above. Do not rewrite an accepted decision; supersede it with a new
record. Corrections are noted in the record with their date.

Records 0001–0005 were carried over from the decision table in `spec/ladder.md`
and keep their original date.
