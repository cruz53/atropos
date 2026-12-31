# Atropos Code Generation

**Document status:** Working draft

## 1. Scope

This document says what the compiler makes from a hardware file and its Programs, and what
the result has to do. So far there is one target, the Arduino UNO Q.

## 2. What Is Made

A folder `generated/Name` beside the hardware file, where `Name` is the name after
`HARDWARE`. It is a complete project for the tools of that controller, and it needs nothing
from the folder of Atropos.

| Part | Contents |
|---|---|
| `src/program.cpp` | The Programs and the I/O links. It is the same for every controller. |
| `src/controller.cpp` | The pins of this controller |
| `src/atropos/`, `src/arduino_uno_q/` | A copy of the runtime, under Apache 2.0 |
| `Name.ino`, `sketch.yaml` | What the Arduino tools need |

Everything is written again each time, so changes belong in the Atropos source. Files that
would not change are left alone. The code belongs to whoever wrote the source.

The logic is made from the same common form that the simulator runs
(`docs/decisions/0022-one-common-form.md`). Every variable shall have the same value after
every scan as in the simulator, with one exception: the last digits of functions such as
`SIN` depend on the library of the C++ compiler.

## 3. The Scan

1. Wait until the scan is due, `EVERY` after the last one was.
2. Read all inputs.
3. Run the Programs in the order of the `TASK`.
4. Write all outputs.

A scan counts as the time that has really passed since the one before, so a timer stays
right even if a scan was late. A scan that is more than a period late is not made up for.

The scan stops for good, until the controller is reset, when

* a whole number is divided by 0,
* a whole number overflows and the project says that this is a fault,
* a scan takes longer than `WATCHDOG`, or
* a loop runs longer than `WATCHDOG`, or than 1 second if there is none.

Outputs then turn off or take their `ELSE` values. This is not a safety function: if the
processor itself hangs, the outputs stay as they are.

## 4. Arduino UNO Q

Everything runs on the microcontroller, and nothing waits for Linux.

| Channel | On the board |
|---|---|
| `D0`–`D13`, `A0`–`A5` as inputs | On at 3.3 V. An open pin is off, because the pull-down resistor is used. **Do not connect 5 V**, even to pins that can take it otherwise. |
| `D0`–`D13`, `A0`–`A5` as outputs | 3.3 V when on. They start turned off. |
| `A0`–`A5` as analog inputs | 0 to 3.3 V, in 16384 steps |
| `A0`, `A1` as analog outputs | 0 to 3.3 V, in 4096 steps. Values outside that range stop at its ends. |
| `LED3_R`, `LED3_G`, `LED3_B` | The red, green, and blue of the light marked 3. Lights 1 and 2 belong to Linux. |

The light LED4 shows the state: blinking green while the program runs, and red after a
fault. After a fault, the reason and the line are also sent to `Serial` every few seconds,
starting one minute after power is applied, because Linux has to be up for that.

The sketch is set to start with the power. The usual setting of the board waits until
Linux is up, with the outputs not under control until then.

Not supported yet: `DEVICE`, forcing and watching values on the board, and keeping values
when the power goes off. The compiler refuses a `DEVICE`; the rest does not exist yet.

## 5. How It Is Checked

A test makes the code of every test program, runs it with random inputs, and compares every
variable after every scan with the simulator. The part for the board is tested with a
pretend board. `compiler/README.md` says how to run both.
