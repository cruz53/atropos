# Atropos Type System Specification

**Document status:** Draft
**Specification version:** 0.1
**Project status:** Pre-alpha

## 1. Scope

This document defines the data types shared by all Atropos control languages,
how variables are declared, and which values may be stored or compared.

This version covers what Ladder Diagram needs. Section 7 lists what is left out.

The type and block names and their behavior follow IEC 61131-3. They have been
checked against published vendor documentation, not yet against the text of the
standard.

## 2. Elementary Types

| Type | Holds | Range | Default |
|---|---|---|---|
| `BOOL` | on or off | `FALSE`, `TRUE` | `FALSE` |
| `SINT` | 8-bit signed integer | -128 to 127 | 0 |
| `INT` | 16-bit signed integer | -32768 to 32767 | 0 |
| `DINT` | 32-bit signed integer | -2147483648 to 2147483647 | 0 |
| `LINT` | 64-bit signed integer | -2^63 to 2^63 - 1 | 0 |
| `USINT` | 8-bit unsigned integer | 0 to 255 | 0 |
| `UINT` | 16-bit unsigned integer | 0 to 65535 | 0 |
| `UDINT` | 32-bit unsigned integer | 0 to 4294967295 | 0 |
| `ULINT` | 64-bit unsigned integer | 0 to 2^64 - 1 | 0 |
| `REAL` | 32-bit IEEE 754 floating point | about ±3.4e38 | 0.0 |
| `LREAL` | 64-bit IEEE 754 floating point | about ±1.8e308 | 0.0 |
| `TIME` | duration, 64-bit signed nanoseconds | about ±292 years | `T#0s` |

These sizes are the same on every target.

## 3. Variable Declarations

Variables are declared in a `VAR` block. `VAR` blocks come after the Program name
and before the first control language body. A Program may have more than one.

```text
PROGRAM Mixer

VAR
    StartPB, StopPB, MotorRun : BOOL;
    SpeedSetpoint             : INT := 1200;
    TankTemp                  : REAL;
    StartDelay                : TON;
END_VAR

LADDER MotorControl

    RUNG MotorSeal
        (StartPB | MotorRun) & !StopPB -> MotorRun;

END_LADDER

END_PROGRAM
```

* Every variable shall be declared before the compiler accepts its use. There is
  no implicit declaration.
* A name shall be declared only once in a Program. Case does not make a name
  different (`language.md` §3.4).
* Variables are visible in every control language body of their Program, and not
  outside it.
* Variables keep their value from one scan to the next.
* The names of elementary types, standard function blocks, and standard elements
  are reserved and shall not be used as variable names.

### 3.1 Initial Values

`:=` gives a variable its initial value. It shall be a constant that fits the
type. A variable without one starts at the default in Section 2. When one
declaration lists several names, they all receive the same initial value.

### 3.2 Function Block Instances

A timer, counter, or other function block instance is declared like any other
variable, with the block type as its type.

A rung that calls the instance restates the type:

```text
RUNG DelayedStart
    StartPB & StartDelay:TON(PT := T#3s) -> MotorRun;
```

The restated type shall match the declaration. It is there so that the rung can
be read, and drawn, without looking up the declaration.

An instance shall not have an initial value.

## 4. Conversions

A value is converted automatically only when the destination can hold **every**
value of the source type exactly:

| From | Converts to |
|---|---|
| `SINT` | `INT`, `DINT`, `LINT`, `REAL`, `LREAL` |
| `INT` | `DINT`, `LINT`, `REAL`, `LREAL` |
| `DINT` | `LINT`, `LREAL` |
| `LINT` | none |
| `USINT` | `UINT`, `UDINT`, `ULINT`, `INT`, `DINT`, `LINT`, `REAL`, `LREAL` |
| `UINT` | `UDINT`, `ULINT`, `DINT`, `LINT`, `REAL`, `LREAL` |
| `UDINT` | `ULINT`, `LINT`, `LREAL` |
| `ULINT` | none |
| `REAL` | `LREAL` |
| `LREAL`, `BOOL`, `TIME` | none |

Anything else is an error. The compiler shall not round, truncate, or wrap a
variable's value without being told to.

`DINT` to `REAL` is therefore an error: a `REAL` holds whole numbers exactly only
up to 16777216. Explicit conversion functions are needed for this and are not
defined yet (Section 7).

### 4.1 Constants

A constant takes the type of whatever it is used with.

* A whole number may be used as any integer type that it fits, or as `REAL` or
  `LREAL`.
* A number with a decimal point or exponent may be used only as `REAL` or
  `LREAL`.
* A constant used as `REAL` or `LREAL` is rounded to the nearest value the type
  can hold.
* `TRUE` and `FALSE` may be used only as `BOOL`, and a time only as `TIME`.

### 4.2 Where Types Are Checked

| Use | Rule |
|---|---|
| Contact | `BOOL` |
| Coil | a declared `BOOL` variable |
| `MOVE(source, destination)` | the source converts to the type of the destination |
| Function block input | the value converts to the type of the input |
| `GT`, `GE`, `LE`, `LT` | both sides convert to one common type; not `BOOL` |
| `EQ`, `NE` | both sides convert to one common type; `BOOL` is allowed |

A comparison shall have a variable on at least one side.

## 5. Standard Function Block Members

Inputs and outputs are read through the instance: `StartDelay.Q`,
`StartDelay.ET`. They shall not be written by a coil or `MOVE`. Only a call
changes them.

| Type | Inputs | Outputs |
|---|---|---|
| `TON`, `TOF`, `TP` | `IN : BOOL`, `PT : TIME` | `Q : BOOL`, `ET : TIME` |
| `R_TRIG`, `F_TRIG` | `CLK : BOOL` | `Q : BOOL` |
| `CTU` | `CU : BOOL`, `R : BOOL`, `PV : INT` | `Q : BOOL`, `CV : INT` |
| `CTD` | `CD : BOOL`, `LD : BOOL`, `PV : INT` | `Q : BOOL`, `CV : INT` |
| `CTUD` | `CU`, `CD`, `R`, `LD : BOOL`, `PV : INT` | `QU`, `QD : BOOL`, `CV : INT` |
| `SR` | `S1 : BOOL`, `R : BOOL` | `Q1 : BOOL` |
| `RS` | `S : BOOL`, `R1 : BOOL` | `Q1 : BOOL` |

Which input and output carry rung power is defined in `ladder.md` §4.6.

Some details are often different between systems. Here they are:

* A timer's `ET` stops at `PT`. In the scan where a timer starts, `ET` is 0, and it grows by
  the time of each scan after that.
* A timer moves only in the scans that call it. If it is skipped, its time stands still. If
  it is called twice in one scan, the time counts once.
* `TOF` keeps `ET` at `PT` after it has finished, until `IN` turns on again. `TP` cannot be
  started again before it has finished.
* `F_TRIG` gives no pulse in the first scan if `CLK` is FALSE from the start.
* Counters count when their input turns on. They stop at the ends of `INT` instead of
  wrapping.
* `CTU.Q` and `CTUD.QU` are on while `CV >= PV`. `CTD.Q` and `CTUD.QD` are on while
  `CV <= 0`, so they are on before the first load.
* If `CU` and `CD` of a `CTUD` turn on in the same scan, `CV` does not change.

The compiler should warn when one instance is called from more than one place in a
Program, because the calls share the same state.

## 6. Relationship to I/O

A declaration does not say whether a variable is a physical input, a physical
output, or internal. Connecting variables to I/O is target configuration
(`execution-model.md` §13.4).

## 7. Not Defined Yet

* Global variables shared between Programs
* Retained variables and constants (`VAR RETAIN`, `VAR CONSTANT`)
* Arrays, structures, enumerations, and strings
* Bit strings (`BYTE`, `WORD`, `DWORD`, `LWORD`) and bit access
* Dates and times of day
* User-defined Functions and Function Blocks

Conversion functions and arithmetic are defined in `structured-text.md` §6 and §7, and
overflow in `project-settings.md` §3.
