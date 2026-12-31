# Atropos Runtime

This folder is for the code that becomes part of a user's machine program: the scan, the
timers, and the I/O for each kind of controller.

| File | Contents |
|---|---|
| `atropos/arithmetic.h` | Calculations that notice overflow and division by zero |
| `atropos/blocks.h` | The standard function blocks: timers, counters, edges, latches |
| `atropos/functions.h` | The standard functions, and scaling of signals |
| `atropos/program.h` | What generated programs are written with: checks, loops, the clock |
| `arduino_uno_q/controller.h` | The scan and the lights of the Arduino UNO Q |

The simulator uses the first three as well (`docs/decisions/0022-one-common-form.md`). They
are plain C++17 headers without memory allocation or exceptions, so that they fit a small
controller. The compiler has a copy of this folder inside, and puts it beside the code that
it makes. A new file has to be added to the list in `engine/embed_runtime.cmake`.

Everything here is under the [Apache License 2.0](LICENSE), not the GPL that covers the
rest of the repository. That is what lets people keep their machine programs to
themselves. `docs/decisions/0021-licenses.md` explains why.

So that it stays true:

* Do not copy code from the compiler or the application into this folder.
* Do not use a library here unless its license also lets the user's program stay closed.
