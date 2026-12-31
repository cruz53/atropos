# Atropos Structured Text Specification

**Document status:** Working draft. The compiler checks it; nothing runs it yet.
**Specification version:** 0.1

## 1. Scope

This document defines the Structured Text (ST) profile of Atropos: what an ST body
looks like, and exactly what each statement and expression does.

The syntax is standard IEC 61131-3 ST wherever this draft covers it. An engineer who
knows ST should find no surprises. Section 9 lists the choices that need review.

## 2. Example

```st
ST FlowCalculation

    // Total only while the pump is proven running.
    IF PumpRun AND FlowOK THEN
        FlowTotal := FlowTotal + FlowRate * ScanSeconds;
    ELSIF ResetPB THEN
        FlowTotal := 0.0;
    END_IF;

    CASE RecipeNumber OF
        1:      BatchTarget := 100.0;
        2, 3:   BatchTarget := 250.0;
        4..9:   BatchTarget := 500.0;
    ELSE
        BatchTarget := 0.0;
    END_CASE;

    BatchTimer(IN := FlowTotal >= BatchTarget, PT := T#2s);
    BatchDone := BatchTimer.Q;

END_ST
```

## 3. Structure

An ST body is `ST`, a name, statements, and `END_ST`. It runs once per invocation of
its Program, in source order with the other bodies (`language.md` §5.3).

Every statement ends with `;`, including `END_IF;` and the other `END_` forms.

Variables are declared in the Program's `VAR` block. An ST body has no declarations
of its own.

## 4. Statements

| Statement | Meaning |
|---|---|
| `X := expression;` | Assignment. The value must convert to the type of `X` (`type-system.md` §4). |
| `IF … THEN … ELSIF … THEN … ELSE … END_IF;` | Runs the first branch whose condition is TRUE. |
| `CASE x OF … ELSE … END_CASE;` | Runs the one branch that lists the value of `x`. |
| `FOR i := a TO b BY c DO … END_FOR;` | Counted loop. |
| `WHILE condition DO … END_WHILE;` | Tests before each pass. |
| `REPEAT … UNTIL condition END_REPEAT;` | Tests after each pass. |
| `EXIT;` `CONTINUE;` | Leaves the innermost loop, or starts its next pass. |
| `Timer1(IN := Run, PT := T#3s);` | Calls a function block instance. |

Conditions shall be `BOOL`. A number is never treated as true or false.

### 4.1 CASE

* `x` shall be an integer. Labels shall be integer constants or ranges `low..high`.
* A value shall not appear in more than one branch.
* Only one branch runs. There is no fall-through.
* If no branch matches and there is no `ELSE`, nothing happens.

### 4.2 FOR

* The start, end, and step values are worked out once, before the first pass.
* `BY` is optional and defaults to 1. It shall be a constant other than 0.
* The loop variable shall be a declared integer. The body shall not assign it.
* If the start is already past the end, the body does not run.
* After the loop, the value of the loop variable is not defined and should not be
  read.

### 4.3 Function Block Calls

Inputs are assigned by name. The type is not restated, because ST has no drawing that
needs it.

* Inputs are assigned in source order, and then the block runs once.
* An input that is not listed keeps its previous value, as in ladder.
* An output is read through the instance: `Timer1.Q`.
* Block pins shall not be assigned directly. Only a call changes them.

A block runs only when its call is reached. A timer called inside an `IF` does not
advance on scans where the `IF` is FALSE. The compiler should warn when a timer is
called inside a conditional branch or loop.

## 5. Expressions

Operators, from highest precedence to lowest. Operators on the same row are applied
from left to right.

| Level | Operators | Operands |
|---|---|---|
| 1 | `( )`, function calls | |
| 2 | `-` (sign), `NOT` | number or `TIME`; `BOOL` |
| 3 | `*`, `/`, `MOD` | numbers; `MOD` integers only |
| 4 | `+`, `-` | numbers, or two `TIME` values |
| 5 | `<`, `>`, `<=`, `>=`, `=`, `<>` | two values of a common type |
| 6 | `AND` | `BOOL` |
| 7 | `XOR` | `BOOL` |
| 8 | `OR` | `BOOL` |

* Comparisons do not chain. `A < B = C` is an error; parentheses are required.
  Vendors disagree about its meaning.
* `NOT A = B` means `(NOT A) = B`, because `NOT` binds more tightly.
* The ladder operators `&`, `|`, and `!` are errors here (`language.md` §2.6). IEC
  allows `&` for `AND`; Atropos does not.
* Powers use `EXPT(base, exponent)`. The `**` operator is not included.

### 5.1 Order of Evaluation

Operands are evaluated from left to right.

`AND` stops at the first FALSE operand, and `OR` stops at the first TRUE one. This
makes a guard such as the following safe:

```st
IF Count <> 0 AND Total / Count > Limit THEN
```

This differs from ladder, where every element is evaluated on every scan. In ladder
that matters because blocks sit in the rung. ST expressions cannot contain block
calls, so nothing is skipped that has to run.

## 6. Arithmetic

* The two operands are converted to the smallest type that holds both exactly, and
  the result has that type. If there is no such type, it is an error.
* Arithmetic on constants alone is worked out by the compiler, and the result is
  itself a constant.
* Integer division drops the fraction: `7 / 2` is 3 and `-7 / 2` is -3. `MOD` takes
  the sign of its left operand.

The result type does not depend on where the result goes:

```st
BigTotal := PartsPerBox * Boxes;   // INT * INT is worked out as INT
```

If `BigTotal` is a `DINT`, this can overflow before it is stored. The compiler should
warn when an arithmetic result is widened.

### 6.1 Overflow and Division by Zero

| Event | Result |
|---|---|
| Integer overflow | Set for the project (`project-settings.md` §3). The default is to wrap and record a recoverable fault. |
| Integer division or `MOD` by zero | Runtime fault (`execution-model.md` §16) |
| `REAL` overflow or division by zero | IEEE 754 infinity or NaN, and a recoverable fault |

## 7. Standard Functions

These may be called from any expression, and are shared with
`function-block-diagram.md`.

| Group | Functions |
|---|---|
| Conversion | `INT_TO_DINT(x)`, `DINT_TO_REAL(x)`, and the same form for any two numeric types; `TRUNC(x)` |
| Limits | `ABS(x)`, `MIN(a, b)`, `MAX(a, b)`, `LIMIT(low, x, high)` |
| Selection | `SEL(condition, when_false, when_true)` |
| Real math | `SQRT`, `LN`, `LOG`, `EXP`, `EXPT`, `SIN`, `COS`, `TAN`, `ASIN`, `ACOS`, `ATAN` |

* `REAL` to integer conversion rounds to the nearest whole number, and exact halves go
  to the even neighbor. `TRUNC` drops the fraction and gives a `DINT`.
* `MIN` and `MAX` take two or more values.
* A value outside the range of the destination is treated as an integer overflow.
* The order of `SEL` follows IEC: the value for FALSE comes first.
* The functions that ST writes as operators, such as `ADD` and `GT`, exist only in FBD.

## 8. Draft Grammar

```ebnf
body       = "ST" ident { statement } "END_ST" ;
statement  = ( assign | fb_call | if | case | for | while | repeat
             | "EXIT" | "CONTINUE" ) ";" ;
assign     = ref ":=" expr ;
fb_call    = ident "(" [ param { "," param } ] ")" ;
param      = ident ":=" expr ;
if         = "IF" expr "THEN" { statement }
             { "ELSIF" expr "THEN" { statement } }
             [ "ELSE" { statement } ] "END_IF" ;
case       = "CASE" expr "OF" { labels ":" { statement } }
             [ "ELSE" { statement } ] "END_CASE" ;
labels     = label { "," label } ;
label      = integer [ ".." integer ] ;
for        = "FOR" ident ":=" expr "TO" expr [ "BY" expr ]
             "DO" { statement } "END_FOR" ;
while      = "WHILE" expr "DO" { statement } "END_WHILE" ;
repeat     = "REPEAT" { statement } "UNTIL" expr "END_REPEAT" ;

expr       = xor { "OR" xor } ;
xor        = and { "XOR" and } ;
and        = compare { "AND" compare } ;
compare    = sum [ ( "<" | ">" | "<=" | ">=" | "=" | "<>" ) sum ] ;
sum        = product { ( "+" | "-" ) product } ;
product    = unary { ( "*" | "/" | "MOD" ) unary } ;
unary      = [ "-" | "NOT" ] primary ;
primary    = literal | function "(" expr { "," expr } ")" | ref | "(" expr ")" ;
```

## 9. Decisions

Decided:

* Overflow is a project setting (§6.1).

Still to review:

1. **Stopping early in `AND` and `OR` (§5.1).** Draft: yes, so guards are safe.
2. **`WHILE` and `REPEAT` (§4).** Draft: allowed, and the task watchdog catches a loop
   that never ends. The alternative is to allow only `FOR`, whose length is known.
3. **`RETURN`.** Left out. It could mean leave this body or leave the whole Program. The
   word is reserved, so that it can be added later.
