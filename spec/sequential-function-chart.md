# Atropos Sequential Function Chart Specification

**Document status:** Working draft. The compiler checks it; nothing runs it yet.
**Specification version:** 0.1

## 1. Scope

This document defines the text form of Sequential Function Chart (SFC), what happens on
each scan, and how a chart is drawn.

IEC 61131-3 defines a text form for SFC. This draft keeps its concepts and most of its
words, and borrows `->`, `(S)`, `(R)`, and contact expressions from Atropos ladder so
that the two read alike. Section 8 lists the differences.

## 2. Example

```sfc
SFC BatchSequence RESET WHEN !EStopOK

    STEP Idle INITIAL
        -> ReadyLight;
    END_STEP

    STEP Filling
        -> FillValve;
        DO CountBatch(ENTRY);
    END_STEP

    STEP Mixing
        -> Mixer;
        -> MixDoneFlag(R);
    END_STEP

    STEP Draining
        -> DrainValve;
        -> MixDoneFlag(S);
    END_STEP

    TRANSITION StartBatch FROM Idle     TO Filling  WHEN StartPB & !Fault;
    TRANSITION Full       FROM Filling  TO Mixing   WHEN HighLevel;
    TRANSITION FillTooLong FROM Filling TO Idle     WHEN GE(Filling.T, T#5m);
    TRANSITION Mixed      FROM Mixing   TO Draining WHEN GE(Mixing.T, T#30s);
    TRANSITION Empty      FROM Draining TO Idle     WHEN !LowLevel;

    ACTION CountBatch : ST
        BatchCount := BatchCount + 1;
    END_ACTION

END_SFC
```

## 3. Steps

A step is active or inactive. Exactly one step shall be marked `INITIAL`.

While a step is active, it can drive outputs and run actions:

| In a step | Meaning | IEC qualifier |
|---|---|---|
| `-> X;` | `X` is TRUE while the step is active, and FALSE otherwise | N |
| `-> X(S);` | `X` becomes TRUE and stays TRUE after the step ends | S |
| `-> X(R);` | `X` becomes FALSE | R |
| `DO A;` | Runs action `A` on every scan while the step is active | N |
| `DO A(ENTRY);` | Runs action `A` once, when the step becomes active | P1 |
| `DO A(EXIT);` | Runs action `A` once, when the step ends | P0 |

* Several steps may drive the same variable with `->`. It is TRUE if any of them is
  active.
* A variable driven by a plain `->` belongs to the chart, which writes it on every scan.
  Driving it from anywhere else gets the duplicate-coil warning (`ladder.md` §4.3).
* A variable shall not be driven by both a plain `->` and `(S)` or `(R)` in one chart.

Each step has two members that any language in the same Program can read:

| Member | Type | Value |
|---|---|---|
| `Filling.X` | `BOOL` | TRUE while the step is active |
| `Filling.T` | `TIME` | How long the step has been active. After it ends, the last value is kept until the step starts again. |

## 4. Transitions

`TRANSITION name FROM step TO step WHEN condition;`

The condition is a ladder contact expression without function blocks, with the same
operators and left-to-right reading (`ladder.md` §4.1). Timing uses the step's own
clock, as in `GE(Mixing.T, T#30s)`.

### 4.1 Choosing One Path

Several transitions may leave the same step. **They are tested in source order, and the
first TRUE one wins.** In the example, if the tank fills on the same scan that
`Filling.T` reaches five minutes, `Full` wins because it is written first.

### 4.2 Running Paths in Parallel

A list of steps starts or ends parallel paths:

```sfc
TRANSITION StartBoth FROM Ready TO (FillA, FillB) WHEN StartPB;
TRANSITION BothDone  FROM (FullA, FullB) TO Mixing WHEN PermissiveOK;
```

A transition from several steps is tested only when all of them are active. It ends them
all together.

## 5. Actions

`ACTION name : language … END_ACTION` holds logic written in ST, LADDER, or FBD. It runs
only when a step asks for it with `DO`.

An action asked for by several active steps still runs once per scan.

**There is no extra scan when a step ends.** An action simply stops running. A timer
called in it stops where it was, and a coil in it keeps its last state. Anything that
must be cleaned up belongs in an `EXIT` action. An output that must turn off with the
step belongs in the step, as `-> X`.

## 6. What Happens on Each Scan

The first time a chart runs, the initial step becomes active and no transition is
tested. On every scan after that:

1. If a `RESET WHEN` or `CLEAR WHEN` condition is TRUE, the chart returns to its initial
   step (§6.1), and steps 2 and 3 are skipped. `EXIT` actions do not run. Otherwise, if
   `HOLD WHEN` is TRUE, the chart is paused (§6.2), and nothing below happens.
2. Transitions from the steps that are already active are tested, in source order. All
   conditions use values from before any step changes. A step can be left by only one
   transition.
3. `EXIT` actions of the steps being left run. Those steps end, and the new steps become
   active.
4. Outputs driven with `->` are written.
5. `ENTRY` actions of newly active steps run.
6. `DO` actions of all active steps run.

Within steps 3 to 6, work is done in the source order of the steps.

A chart moves at most one transition along each path per scan. **Every step that becomes
active stays active for at least one whole scan**, even if the transition after it is
already TRUE.

### 6.1 Reset and Clear

A chart can have any of the three conditions `RESET`, `CLEAR`, and `HOLD`, written in this
order:

```sfc
SFC BatchSequence RESET WHEN !EStopOK CLEAR WHEN ClearPB HOLD WHEN GuardOpen
```

| | Goes to the initial step | Variables set with `(S)` |
|---|---|---|
| `RESET WHEN` | Yes | Keep their values |
| `CLEAR WHEN` | Yes | Turned off |

* The chart is held in its initial step for as long as the condition is TRUE. That step
  starts again on the first scan, so its time restarts and its `ENTRY` actions run once.
* Plain `->` outputs turn off, except those of the initial step.
* `CLEAR` turns off every variable that a step of this chart drives with `(S)`. This
  happens before the outputs of the initial step are written. Variables set inside an
  action are not included.
* If both are TRUE, `CLEAR` applies.

`RESET` keeps `(S)` variables because the chart cannot know whether turning them off is
safe. `CLEAR` is for when the program's author does know.

### 6.2 Hold

`HOLD WHEN` pauses a chart where it is, and lets it go on from the same place. It is for a
guard that is opened, a jam downstream, or a pause button in the middle of a batch: cases
where starting over would waste the batch.

While the condition is TRUE:

* no transition is tested, so the active steps stay active
* the time of each step stops, and goes on from the same value afterwards
* plain `->` outputs turn off, so that a valve or motor is not left running
* variables set with `(S)` keep their values
* no action runs, and `ENTRY` actions do not run again afterwards

If the chart has not started yet, it starts when the condition becomes FALSE. `RESET` and
`CLEAR` apply even while a chart is held.

An output that must stay on during a hold, such as a clamp, should be driven with `(S)`.

None of these conditions is a safety function. They shall not take the place of a
hardwired or safety-rated stop.

## 7. Checks

The compiler shall reject a chart if:

* it does not have exactly one `INITIAL` step
* a transition names a step that does not exist
* a step cannot be reached
* parallel paths can leave without joining, or can be entered partway

It should warn about a step that nothing leaves, and about a transition that can never
win because one above it from the same step has the same condition.

## 8. Differences from the IEC Text Form

| IEC 61131-3 | Atropos |
|---|---|
| `INITIAL_STEP Idle: … END_STEP` | `STEP Idle INITIAL … END_STEP` |
| `FillValve(N);` | `-> FillValve;` |
| `Alarm(S);` | `-> Alarm(S);` |
| `TRANSITION FROM A TO B := cond; END_TRANSITION` | `TRANSITION name FROM A TO B WHEN cond;` |
| Priority of transitions is set separately | Source order |
| `L`, `D`, `SD`, `DS`, `SL`, and `P` qualifiers | Not included; use the step time |

## 9. Drawing

* The initial step is drawn at the top with a double border.
* Each step is a box with its outputs and actions listed beside it.
* Each transition is a bar across the line between steps, labeled with its name and
  condition.
* Transitions that leave one step branch from a single line, left to right in source
  order, and are numbered in the order they are tested.
* Parallel paths start and end at a double line.
* Each step is drawn once. A transition to a step that is already drawn elsewhere ends in
  an arrow with that step's name.
* Actions written in LADDER or FBD are drawn below the chart.

## 10. Draft Grammar

```ebnf
body       = "SFC" ident [ "RESET" "WHEN" contact_expr ]
             [ "CLEAR" "WHEN" contact_expr ]
             [ "HOLD" "WHEN" contact_expr ]
             { step | transition | action } "END_SFC" ;
step       = "STEP" ident [ "INITIAL" ] { output | run } "END_STEP" ;
output     = "->" ref [ "(" ( "S" | "R" ) ")" ] ";" ;
run        = "DO" ident [ "(" ( "ENTRY" | "EXIT" ) ")" ] ";" ;
transition = "TRANSITION" ident "FROM" steps "TO" steps "WHEN" contact_expr ";" ;
steps      = ident | "(" ident "," ident { "," ident } ")" ;
action     = "ACTION" ident ":" ( "ST" | "LADDER" | "FBD" )
             (* contents of a body in that language *) "END_ACTION" ;
```

`contact_expr` is `expr` from `ladder.md` §6, without `fb_call`.

## 11. Decisions

Decided:

* No extra scan when a step ends (§5).
* `RESET WHEN` keeps `(S)` variables, and `CLEAR WHEN` turns them off (§6.1).
* `HOLD WHEN` pauses a chart (§6.2).

Still to review:

1. **Outputs during a hold (§6.2).** Draft: plain outputs turn off. The alternative is to
   leave them as they were, which would keep a filling valve open.
2. **Timed qualifiers (§8).** Draft: left out, because the step time covers them.
