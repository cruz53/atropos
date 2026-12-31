# Atropos Function Block Diagram Specification

**Document status:** Working draft, not implemented
**Specification version:** 0.1

## 1. Scope

This document defines the text form of Function Block Diagram (FBD), how it runs, and
how it is drawn.

IEC 61131-3 defines FBD as a drawing, so there is no standard text form to follow. The
syntax here is an Atropos design. The blocks and their behavior are IEC.

## 2. The Idea

An FBD is a set of boxes joined by wires. In text, **each statement is one box**, and a
name stands for each wire that needs one.

```fbd
FBD TankControl

    NETWORK HighTempAlarm
        WIRE TooHot := GT(TankTemp, 80.0);
        AlarmDelay:TON(IN := TooHot, PT := T#3s);
        AND(AlarmDelay.Q, !AlarmBypass) -> HighTempAlarm;

    NETWORK SpeedCommand
        WIRE Trimmed := ADD(SpeedSetpoint, SpeedTrim);
        WIRE Limited := LIMIT(0.0, Trimmed, MaxSpeed);
        SEL(PumpRun, 0.0, Limited) -> SpeedOut;

END_FBD
```

The first network draws as:

```text
             +------+      AlarmDelay
  TankTemp --|  GT  |     +---------+     +-----+
      80.0 --|      |-----|IN  TON Q|-----| AND |---- HighTempAlarm
             +------+     |         |     |     |
                   T#3s --|PT     ET|  +-o|     |
                          +---------+  |  +-----+
                        AlarmBypass ---+
```

Changing one box changes one line of text.

## 3. Statements

A network is `NETWORK`, a name, and one or more statements. It ends at the next
`NETWORK` or at `END_FBD`. Network names shall be unique within the body.

| Statement | Draws as |
|---|---|
| `WIRE name := function(inputs);` | A function box whose output wire has a name |
| `function(inputs) -> Variable;` | A function box that drives a variable |
| `Instance:Type(PIN := value, …);` | A function block box |
| `source -> Variable;` | A wire from a variable or block output to a variable |

`->` may be repeated to drive several variables, as in ladder.

### 3.1 Wires

* `WIRE` creates the name. A wire is visible only in its own network, below the line
  that creates it.
* A wire has exactly one source and may be used any number of times.
* Its type is the type of the function's result.
* A wire shall not have the same name as a declared variable.
* A name that is neither a wire nor a declared variable is an error, so a mistyped
  wire is always caught.
* A wire does not keep its value between scans. Use a variable for that.

### 3.2 Inputs

An input is a variable, a constant, a wire, or a block output such as `AlarmDelay.Q`.

`!` in front of a `BOOL` input inverts it and draws as a circle on the pin. It applies
to one input only, as in ladder.

Function inputs are listed in order. Function block inputs are named, and **every pin
is assigned by name**, including the one that rung power drives in ladder.

A box shall not be written inside another box's inputs. Each box has its own line.

### 3.3 Functions

| Group | Functions |
|---|---|
| Logic | `AND`, `OR`, `XOR` (two or more `BOOL` inputs) |
| Comparison | `GT`, `GE`, `EQ`, `LE`, `LT`, `NE` |
| Arithmetic | `ADD`, `MUL` (two or more inputs), `SUB`, `DIV`, `MOD` |
| Others | Every function in `structured-text.md` §7 |

Types, overflow, and division by zero follow `type-system.md` and
`structured-text.md` §6.

## 4. Execution

* Networks run in source order.
* Statements in a network run in source order. Because a wire can be used only below the
  line that creates it, source order always agrees with the direction of flow.
* Every box runs on every scan. Nothing is skipped.
* A value written to a variable can be read by the statements below it.

Execution order therefore never depends on where a box is drawn.

### 4.1 Feedback

A wire cannot loop back. Feedback goes through something that keeps its value: a
variable, or the output of a block that is called further down.

```fbd
NETWORK SealIn
    WIRE Demand := OR(StartPB, MotorRun);
    AND(Demand, !StopPB) -> MotorRun;
```

Here `MotorRun` is read before it is written, so the first box sees the value from the
previous scan. The drawing shows the name at both ends instead of a wire that loops
back, so that the one-scan delay is visible.

## 5. Drawing

The drawing depends only on the source:

* A box is placed one column to the right of the rightmost box that feeds it.
* Boxes in the same column are placed from top to bottom in source order.
* Variables and constants are drawn as labels at the pins they feed.
* A wire is drawn as a line. Its name may be shown.

## 6. Draft Grammar

```ebnf
body      = "FBD" ident network { network } "END_FBD" ;
network   = "NETWORK" ident statement { statement } ;
statement = ( wire | block | output ) ";" ;
wire      = "WIRE" ident ":=" call ;
block     = ident ":" ident "(" [ pin { "," pin } ] ")" ;
output    = ( call | input ) "->" ref { "->" ref } ;
call      = function "(" input { "," input } ")" ;
pin       = ident ":=" input ;
input     = [ "!" ] ref | literal ;
```

## 7. Decisions to Review

1. **One box per line (§3.2).** Draft: always. Allowing `AND(GT(a, b), c)` would save
   naming some wires, but one line could then hold several boxes.
2. **Feedback (§4.1).** Draft: allowed through variables and block outputs, and shown by
   name. The compiler could also warn about it.
3. **`EN` and `ENO`.** Left out. Every box always runs. Conditional execution uses `SEL`
   or a different language.
4. **The word `WIRE`.** `LET` or `NET` would also work.
