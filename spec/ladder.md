# Atropos Ladder Textual Representation — Working Draft

**Document status:** Working draft
**Revision:** 0.6 (2026-12-30)
**Supersedes:** ladder-exploration.md rev 0.1–0.2. The candidate-syntax
evaluation is complete; this document describes the adopted Atropos ladder
format. The rejected alternatives (instruction-stream, pure-expression, and
fully-structural forms) are of historical interest only and live in git
history.

---

## 0. Decision Record

| # | Question | Decision |
|---|----------|----------|
| D1 | Canonical ladder text format | **Adopted as specified in this document**: expression syntax for contact topology, element syntax for stateful/non-boolean/targeted constructs, joined by `->`. |
| D2 | Operator binding in contact expressions | **Power-flow binding: no operator precedence, strict left-to-right accumulation** (§4.1). A trailing series contact guards everything before it, matching graphical rung reading. No mandatory parenthesization. No whitespace significance; `;` terminates the rung. |
| D3 | Element naming | **IEC 61131-3 names** (`TON`, `R_TRIG`, `GT`, `MOVE`, coil qualifiers `S`/`R`). Vendor mnemonics are not part of the language. A Logix-mnemonic *import* translator remains a possible future tool. |
| D4 | Rung structure | **One statement per rung** (§4.5). Possible future extensions noted there (`MULTIRUNG` grouping; a shortened, name-optional rung keyword) — recorded, not adopted. |
| D5 | Implementation language | **C++ from the start, kept for production** (§8). |
| D6 | Scope of `!` | **Contacts only.** `!` applies to one variable reference, never to a group or an element (§4.7). |
| D7 | Power flow through function blocks | **Defined power input and power output per block type**, and a defined power input at every position in a rung (§4.6). |
| D8 | Telling coils, actions, and boolean elements apart | **Reserved standard-element names** (§4.8). |
| D11 | Where a function block instance is declared | **In the Program's `VAR` block**; the rung restates the type (`type-system.md` §3.2). |
| D13 | Two coils on one variable | **Last write wins, with a compiler warning** (§4.3). |

Each decision is recorded in `docs/decisions/`.

Still open, carried to normative `ladder.md`: comparison element form, edge-contact sugar, rung comments,
action-element catalog (§7).

---

## 1. Design Principle

Ladder Diagram's information content is a two-dimensional topology: series
elements, parallel branches, power flow from left rail to right rail. Text
is one-dimensional, so a textual ladder format is an answer to the
question: *where does the topology go?*

The Atropos answer:

> **Encode topology (semantic). Refuse to encode layout (presentation).**

There is no layout information in Atropos ladder source — no grid
positions, no wire coordinates, no drawing metadata. The graphical
rendering is a pure, deterministic function of the parsed source: one
canonical picture per rung, no layout diffs, ever. The `gofmt` philosophy
applied to ladder.

Historical formats fail in one of two directions, and the Atropos format
is defined against both: *layout serialization* (the PLCopen XML failure —
unreadable, undiffable), and *grammar borrowing* (forcing ladder into an
instruction stream or a pure boolean-expression language, which either
hides the topology or cannot express timers, one-shots, and data moves
in-rung).

## 2. Format Rules

1. A **rung** is exactly one statement: a contact expression, one or more
   `->` targets, terminated by `;`. Whitespace and line breaks are
   insignificant everywhere; the semicolon ends the rung.

2. **Contact expression.** Series is `&`, parallel is `|`, grouping is
   `(...)`. There are two contacts:

   | Source | Contact | Passes power when |
   |---|---|---|
   | `Var` | normally open, `--] [--` | `Var` is TRUE |
   | `!Var` | normally closed, `--]/[--` | `Var` is FALSE |

   `!` applies to a single variable reference only (§4.7).

3. **Power-flow binding (no precedence).** The expression is read strictly
   left to right, exactly as a rung is read. Each operator combines the
   *entire structure built so far* with the next single term:
   - `<so-far> & X` — X in series with everything built so far.
   - `<so-far> | X` — X as a parallel branch across everything built so
     far.
   A "term" is one contact, one boolean-valued element, or one
   parenthesized group. **A parallel branch containing more than one
   element must be parenthesized.** Full treatment in §4.1.

4. **Targets** (right of `->`) are elements: coil `Var`, set coil
   `Var(S)`, reset coil `Var(R)`, function block invocation
   `Inst:Type(params)`, and action elements (`MOVE(Src, Dst)`-style).
   Multiple targets stack outputs on one power rail. Every target receives
   the same rung power, and targets execute in source order.

5. **Stateful and boolean-valued elements may appear in the series
   chain.** When reached, they execute; their boolean output (for a
   function block, its power output, §4.6) continues power flow. Combined with the
   no-short-circuit rule (§4.2), an in-rung timer executes every scan
   regardless of upstream contact state — the behavior a timer requires.

6. The contact-expression grammar is **closed**: contacts, boolean-valued
   elements, `& | !`, and parentheses only. No arithmetic, no assignment,
   no general expressions. Pressure to open it is pressure to write
   Structured Text, and ST exists.

7. **Rendering rule.** The graphical view is derived from the parse tree:
   left-operand accumulation renders as the upper/left structure, each
   `|` term renders as a branch below it, series order is left-to-right.

## 3. The Format Against Representative Logic

Eight canonical rungs covering the constructs that break naive textual
formats. Each is shown as the graphical rung and its Atropos source.
Graphical notation:

```text
--] [--    normally-open contact (examine if closed)
--]/[--    normally-closed contact (examine if open)
--( )--    output coil
--(S)--    set coil (latch)
--(R)--    reset coil (unlatch)
+------+
| BLOK |   function block / instruction block
+------+
```

### R1 — Seal-in motor start (classic 3-wire control)

```text
     StartPB      StopPB               MotorRun
----+---] [---+----]/[-------------------( )------
    |         |
    | MotorRun|
    +---] [---+
```

```text
RUNG MotorSeal
    (StartPB | MotorRun) & !StopPB -> MotorRun;
```

The parenthesized group is the parallel start/seal pair; `& !StopPB` puts
the stop contact in series after it; `->` drives the coil. The most common
rung in industry is one line, and the mapping is line-of-sight.

### R2 — Parallel branch with a series sub-condition

```text
     HighLevel                          FillValve
----+---] [------------------+------------( )------
    |                        |
    | ManualFill  FillEnable |
    +---] [---------] [------+
```

```text
RUNG FillControl
    HighLevel | (ManualFill & FillEnable) -> FillValve;
```

`| (…)` parallels the group across `HighLevel`. The branch keeps its
parentheses because it contains two elements (rule 3: the thing after `|`
is one term).

### R3 — Nested branch, series guard, two outputs

The `Fault` contact guards the **entire** parallel structure; two coils
are driven from the same power rail.

```text
     Auto      Sensor1                  Fault      Conveyor
----+--] [--+---] [---+--+---------------]/[---+-----( )------
    |       |         |  |                     |
    |       | Sensor2 |  |                     |  AlarmReset
    |       +---] [---+  |                     +-----( )------
    |                    |
    | Manual  Override   |
    +--] [------] [------+
```

```text
RUNG ConveyorPermissive
    Auto & (Sensor1 | Sensor2) | (Manual & Override) & !Fault
        -> Conveyor
        -> AlarmReset;
```

Read as power flow, left to right:

| Step | Source consumed | Structure built |
|---|---|---|
| 1 | `Auto` | contact |
| 2 | `& (Sensor1 \| Sensor2)` | sensor branch in series after Auto |
| 3 | `\| (Manual & Override)` | Manual·Override as a parallel branch across ALL of the above |
| 4 | `& !Fault` | Fault NC in series after the whole parallel structure |

No outer parentheses required: unadorned left-to-right reading places the
guard on the main rung, blocking everything — exactly as the picture
reads. This rung is the motivating case for decision D2.

### R4 — Comparison in-rung (non-boolean data entering ladder)

```text
    +--------------+     PumpRun        HighTempAlarm
----| GT           |-------] [--------------( )------
    | TankTemp     |
    | 80.0         |
    +--------------+
```

```text
RUNG HighTemp
    GT(TankTemp, 80.0) & PumpRun -> HighTempAlarm;
```

A boolean-valued IEC comparison element is a contact-like term in the
expression. (Function style vs an operator-island sugar such as
`[TankTemp > 80.0]` is open — §7.)

### R5 — Function block mid-rung (power flows through the block)

The single most important test case: **an in-rung TON must execute every
scan** or its timing state corrupts.

```text
    RunCmd     +--------------+           Motor
------] [------| TON  Timer1  |-------------( )------
               | PT:  T#3s    |
               +--------------+
```

```text
RUNG DelayedMotor
    RunCmd & Timer1:TON(PT := T#3s) -> Motor;
```

The FB invocation is a term in the series chain. When the scan reaches
this rung, `Timer1` executes with `IN` = power flow at its position; its
`Q` continues the chain (§4.6). Per §4.2, `Timer1` executes every scan even while
`RunCmd` is false.

Under one-statement-per-rung the split idiom is two named rungs, each
independently addressable in diagnostics:

```text
RUNG AuxTimer
    MotorRun -> AuxDelay:TON(PT := T#3s);

RUNG AuxOut
    AuxDelay.Q -> AuxContactor;
```

### R6 — One-shot / rising-edge

```text
    FloatSw    Cycle_ONS              CycleStart
------] [------[R_TRIG]-----------------( )------
```

```text
RUNG CycleTrigger
    FloatSw & Cycle_ONS:R_TRIG() -> CycleStart;
```

Edge detection uses the IEC blocks `R_TRIG` (rising) and `F_TRIG`
(falling) as ordinary in-rung FB instances — no special grammar. A
contact-level sugar (e.g., `^Var`) remains open (§7).

### R7 — Set / reset pair

```text
    OverTemp                           HeaterFault
------] [--------------------------------(S)------

    ResetPB     OverTemp               HeaterFault
------] [---------]/[--------------------(R)------
```

```text
RUNG FaultSet
    OverTemp -> HeaterFault(S);

RUNG FaultClear
    ResetPB & !OverTemp -> HeaterFault(R);
```

`(S)` sets on true power flow; `(R)` clears on true power flow; neither
acts on false — aligned to IEC set/reset coil semantics.

### R8 — Data move (no boolean output at all)

```text
    CalcDone   +------------------+
------] [------| MOVE             |
               | Src: FlowTotal   |
               | Dst: HMI_Display |
               +------------------+
```

```text
RUNG PublishTotal
    CalcDone -> MOVE(FlowTotal, HMI_Display);
```

A non-boolean action is a terminal element: it executes when power flow at
its `->` is true. It cannot appear in the series chain — nothing flows out
of it — and the grammar enforces that by construction.

Arguments are source, then destination. IEC 61131-3 defines `MOVE` as a
function with one input and one result; the ladder action form writes that
result to the destination argument.

---

## 4. Semantic Rules

### 4.1 Operator binding — power-flow binding (decided, D2)

**The hazard this rule eliminates.** Under conventional programming-language
precedence (`&` binding tighter than `|`), source like R3 written without
outer parentheses would attach a trailing `& !Fault` to only the last
branch, while its layout suggests it guards everything. Indentation that
lies about the parse is a wrong-motor-starts class of bug: a reviewer
reads the indentation, not a precedence table.

**The rule.**

> No operator precedence. The expression is consumed strictly left to
> right. Each `&` places the next term in series with the entire structure
> built so far; each `|` places the next term in parallel across the
> entire structure built so far. Parentheses create a nested sub-structure
> that is then treated as one term. Whitespace is insignificant; the rung
> terminates at `;`.

Both possible readings of the R3 shape, drawn — the format's rule selects
the first:

**Power-flow binding (Atropos) — `Fault` guards everything:**

```text
     Auto      Sensor1                  Fault      Conveyor
----+--] [--+---] [---+--+---------------]/[---------( )------
    |       |         |  |
    |       | Sensor2 |  |
    |       +---] [---+  |
    | Manual  Override   |
    +--] [------] [------+
```

**Conventional precedence (rejected) — `Fault` guards only one branch:**

```text
     Auto      Sensor1                             Conveyor
----+--] [--+---] [---+--+--------------------------( )------
    |       |         |  |
    |       | Sensor2 |  |
    |       +---] [---+  |
    |                    |
    | Manual  Override  Fault
    +--] [------] [------]/[--+
```

**Documented consequences, accepted:**

1. **Branch grouping.** `A | B & C` means `(A | B) & C` — C in series
   after the branch — not `A | (B & C)`. To put a multi-element series
   inside a branch, parenthesize the branch: `A | (B & C)`. Teaching rule:
   *the thing after `|` is one branch; if the branch has more than one
   element, wrap it.* The R3 walk-through table (§3) is the teaching
   example.
2. **Cross-language divergence.** The same character sequence would parse
   differently in Structured Text, which follows conventional precedence
   per IEC. Mitigation is deliberate surface separation: ladder uses the
   symbols `& | !`; ST uses the keywords `AND OR NOT`. `ladder.md` and
   `structured-text.md` shall each state this divergence explicitly, and
   the formatter/linter shall flag `AND`/`OR`/`NOT` keywords in a ladder
   contact expression as errors — never accept them as aliases.
3. **Formatter obligation.** The canonical formatter shall indent
   continuation lines to reflect power-flow accumulation so that layout
   and parse can never disagree in formatted source.

**Parser note.** Power-flow binding is *simpler* to implement than
conventional precedence — one flat left-associative loop instead of
stratified precedence levels (§6 grammar).

### 4.2 Short-circuit evaluation — no short-circuit (adopted)

Whether `Sensor2` is evaluated when `Sensor1` is already true is
unobservable for plain contacts. With a function block in a branch it is
the whole ballgame: a skipped TON accumulates wrong state. Rule:

> **No short-circuit.** Every element in a rung's expression is
> evaluated/executed on every scan in which the rung is reached.

Optimizers may skip evaluation only where skipping is provably
unobservable (pure contacts).

### 4.3 Multiple writes to one coil (D13, proposed)

When two coils drive the same variable, the last one to execute wins, as with a
mainstream output coil. Real ladder bugs live here, so the compiler shall warn
when a variable is driven by more than one coil in a Program and at least one of
them is a normal coil.

Set and reset coils on the same variable are meant to be used together and
produce no warning by themselves.

An annotation that accepts a specific duplicate, so that the intent is visible in
the diff, is planned. Its syntax is not defined yet.

### 4.4 Element naming — IEC 61131-3 vocabulary (decided, D3)

Element vocabulary follows IEC 61131-3: standard function blocks (`TON`,
`TOF`, `TP`, `CTU`, `CTD`, `CTUD`, `R_TRIG`, `F_TRIG`, `RS`, `SR`),
standard functions for boolean-valued elements (`GT`, `GE`, `EQ`, `NE`,
`LE`, `LT`), the `MOVE` action element, with any later action elements
enumerated against the IEC standard function set, and coil qualifiers
`(S)`/`(R)` for the IEC set and reset coils. Vendor mnemonics are not part of the language:
the concern they addressed was vendor IP exposure, which IEC vocabulary
resolves while strengthening the conformance path (language.md §2.3). A
Logix-mnemonic *import* translator for migrating existing programs remains
a possible future tool and is unaffected by this decision.

### 4.5 Rung structure — one statement per rung (decided, D4; revisit noted)

A `RUNG` contains exactly one statement. Multi-step logic is written as
multiple named rungs (R5 split form, §3). Rationale: several complex
multi-line statements under one rung name, differentiated only by
semicolons, would blur diagnostics, review, and the one-rung-one-picture
graphical mapping. `END_RUNG` is unnecessary and absent from the grammar;
`;` terminates the rung. Every drawn rung has a name, so diagnostics and
cross-references address rungs unambiguously.

**Recorded for possible revisit — not adopted:**

* **`MULTIRUNG` grouping.** An explicit construct for a named group of
  related rungs, preserving one-statement-per-rung inside it while giving
  the group a shared name/comment for organization and review:

  ```text
  MULTIRUNG AuxContactorControl
          MotorRun -> AuxDelay:TON(PT := T#3s);
          AuxDelay.Q -> AuxContactor;
  END_MULTIRUNG
  ```

* **Shortened, name-optional rung keyword.** For trivial rungs where
  naming is friction, a short form — e.g. `R` with an optional name —
  with the compiler assigning a stable auto-number for diagnostics:

  ```text
  R  AuxDelay.Q -> AuxContactor;          // anonymous; diagnostics: R#7
  R AuxOut: AuxDelay.Q -> AuxContactor;   // short form, still named
  ```

  Tension to resolve before adopting: auto-numbers are not stable across
  insertions, which degrades diffs and cross-references — the exact
  problems named rungs solve. A hybrid (anonymous allowed only inside a
  named `MULTIRUNG`) might bound the damage.

If field experience shows rung-name fatigue, these are the starting
points; multi-statement rungs under a single plain `RUNG` remain rejected.

### 4.6 Power flow through a rung (D7)

Every position in a rung has a defined **power input**. This matters most
for function blocks, whose state depends on it.

**Position rules.**

1. The power input of a rung's contact expression is the left rail, which
   is always TRUE.
2. The first term of an expression receives the expression's power input.
3. In `<so-far> & X`, `X` receives the power output of `<so-far>`.
4. In `<so-far> | X`, `X` receives the power input of the *enclosing
   expression*: a parallel branch starts where the structure it spans
   starts. The result is the OR of the two power outputs.
5. A parenthesized group passes the power input at its position to the
   expression inside it.
6. Every `->` target receives the power output of the whole expression.

**Element rules.** Given power input `P`:

| Element | Power output |
|---|---|
| Contact `Var` | `P AND Var` |
| Contact `!Var` | `P AND NOT Var` |
| Boolean element, e.g. `GT(a, b)` | `P AND` its result |
| Function block | its power output pin after it executes with its power input pin set to `P` |

A function block's power output is **not** ANDed with `P`. A `TOF` whose
input has just gone FALSE still passes power until its time elapses.

**Power pins of the standard function blocks.**

| Type | Power input | Power output | Remaining inputs (parameters) |
|---|---|---|---|
| `TON`, `TOF`, `TP` | `IN` | `Q` | `PT` |
| `R_TRIG`, `F_TRIG` | `CLK` | `Q` | none |
| `CTU` | `CU` | `Q` | `R`, `PV` |
| `CTD` | `CD` | `Q` | `LD`, `PV` |
| `CTUD` | `CU` | `QU` | `CD`, `R`, `LD`, `PV` |
| `SR` | `S1` | `Q1` | `R` |
| `RS` | `S` | `Q1` | `R1` |

* Assigning the power input pin in the parameter list is an error; the rung
  already drives it.
* Other outputs are read through the instance, for example
  `PartCount.QD`.
* An input that is not assigned keeps its value from the previous
  invocation, or its initial value if it has never been assigned.
* When a block is a `->` target, its power output is not used by the rung.

```text
RUNG CountParts
    PartEye & !Jam -> PartCount:CTUD(CD := RejectEye, R := CountReset, PV := 24);

RUNG CaseFull
    PartCount.QU -> CaseReady;
```

**Function blocks in parallel branches.** By rule 4, the position of a
block decides what drives it:

| Source | `T1.IN` |
|---|---|
| `A & T1:TON(PT := T#3s)` | `A` |
| `A & (B \| T1:TON(PT := T#3s))` | `A` |
| `A \| (B & T1:TON(PT := T#3s))` | `B` |
| `A \| T1:TON(PT := T#3s)` | always TRUE (left rail) |

The last form is legal but rarely intended. The compiler should warn when a
function block's power input is connected directly to the left rail.

Power pins for user-defined Function Blocks depend on the Function Block
declaration syntax and remain open (§7).

### 4.7 Negation applies to contacts only (D6)

`!` is the normally-closed contact. It may precede a variable reference
(`!StopPB`, `!Timer1.Q`) and nothing else. `!(A | B)`, `!GT(a, b)`,
`!T1:TON(...)`, and `!!A` are errors.

A contact inverts one variable. There is no contact that inverts a group,
so `!(A | B)` would have no direct drawing, and the renderer would have to
rewrite the logic to show it. The programmer writes the drawable form
instead:

| Intent | Write | Drawn as |
|---|---|---|
| neither `A` nor `B` | `!A & !B` | two normally-closed contacts in **series** |
| not both `A` and `B` | `!A \| !B` | two normally-closed contacts in **parallel** |
| timer not done | `!T1.Q`, in a rung after the one that runs `T1` | one normally-closed contact |
| not greater than | `LE(a, b)` | the opposite comparison |

For `REAL` operands the opposite comparison is not an exact inverse: if either
value is NaN, `GT` and `LE` are both FALSE. Where that matters, drive a coil
from the comparison and use its normally-closed contact.

The diagnostic for a negated group should show the equivalent contact form.
The renderer shall never rewrite logic to make it drawable.

### 4.8 Reserved standard-element names (D8)

`HeaterFault(S)` and `MOVE(a, b)` have the same shape: a name followed by
parentheses. The name decides which one it is:

* An **action name** (`MOVE`) begins an action element. It is valid only as
  a `->` target.
* A **boolean element name** (`GT`, `GE`, `EQ`, `LE`, `LT`, `NE`) begins a
  boolean element. It is valid only in the contact expression.
* Any other name is a variable reference. As a `->` target it may carry one
  qualifier, `(S)` or `(R)`.

These names, and the names of types and standard function blocks, are reserved.
They shall not be declared as variables, instances, or Program Organization
Units. `S` and `R` are not reserved: they are
qualifiers only inside the parentheses after a coil, so a variable or
parameter may still be named `R`.

The parser can therefore classify every element from the name and the token
after it, without the symbol table. The limit of this rule is that ladder
cannot yet call user-defined Functions; adding that requires revisiting it
(§7).

---

## 5. (Reserved)

Section retained to keep cross-references from earlier revisions stable;
the candidate comparison matrix that occupied it is superseded and lives
in git history.

## 6. Draft Grammar (non-normative)

```ebnf
body      = "LADDER" ident { rung } "END_LADDER" ;
rung      = "RUNG" ident stmt ;
stmt      = expr target { target } ";" ;
target    = "->" element ;
element   = fb_call | action | coil ;
coil      = ref [ "(" ("S" | "R") ")" ] ;            (* S, R: not reserved, §4.8 *)
fb_call   = ident ":" ident "(" [ param { "," param } ] ")" ;
action    = action_name "(" arg { "," arg } ")" ;
action_name = "MOVE" ;                                (* reserved, §4.8 *)
param     = ident ":=" value ;
arg       = value ;
value     = time_lit | number | bool_lit | ref ;
bool_lit  = "TRUE" | "FALSE" ;                        (* values only, not contacts *)

(* power-flow binding: one flat left-associative chain, & and | equal *)
expr      = term { ("&" | "|") term } ;
term      = contact
          | "(" expr ")"
          | fb_call
          | bool_elem ;
contact   = [ "!" ] ref ;                             (* NO: Var   NC: !Var *)
bool_elem = bool_name "(" arg "," arg ")" ;
bool_name = "GT" | "GE" | "EQ" | "LE" | "LT" | "NE" ; (* reserved, §4.8 *)
ref       = ident { "." ident } ;                     (* first ident not reserved *)
time_lit  = ("T"|"t") "#" duration ;                 (* T#3s, T#500ms, T#1m30s *)
```

`ident`, `number`, and `time_lit` follow the lexical rules in `language.md`
§3.4, which are the authority where this sketch is less precise.

A compiler may limit the size of a rung. The limit shall be no lower than 1000
elements and 100 levels of parentheses, and exceeding it shall be an error.

Known gaps for normative `ladder.md`: rung comments as metadata;
edge-contact sugar; full catalog enumeration; string literals.

## 7. Remaining Decisions for Normative `ladder.md`

1. The source annotation that suppresses the duplicate-coil warning (§4.3).
2. Comparison element form: function style `GT(TankTemp, 80.0)` only, or
   an operator-island sugar `[TankTemp > 80.0]`.
3. Edge-contact sugar (e.g., `^Var` as an anonymous `R_TRIG`) — or always
   require explicit named instances.
4. Rung comment syntax, and whether comments attach to the rung as
   metadata (surviving round-trip to graphics) or remain plain source
   comments.
5. Action-element catalog scope for v0.1 (minimum viable: `MOVE`; then
   `ADD`/`SUB`-class, or defer all arithmetic to ST).
6. `MULTIRUNG` and short-form rung keyword (§4.5) — parked unless
   rung-name fatigue materializes.
7. Resolved: instances are declared in `VAR` (`type-system.md` §3.2).
8. Power pins for user-defined Function Blocks (§4.6).
9. Calling user-defined Functions from ladder (§4.8).

## 8. Implementation Note (D5)

The compiler is implemented in **C++ from the start** and that codebase is
kept for production; no intermediate prototype in another language.
Recorded rationale: maintainer C++ fluency is developing, and a
Python-first step would increase, not decrease, the difficulty of owning
the production codebase — a later rewrite would land on the maintainer
least served by it. Consequence accepted: slower early iteration while
semantics are fluid, offset by the eight canonical rungs in this document
serving as the fixed semantic target and the seed of the conformance test
suite (`tests/conformance/`). Recorded as decision 0005 in
`docs/decisions/`.
