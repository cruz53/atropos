# Atropos Runtime

This folder is for the code that becomes part of a user's machine program: the scan, the
timers, and the I/O for each kind of controller.

| File | Contents |
|---|---|
| `atropos/arithmetic.h` | Calculations that notice overflow and division by zero |
| `atropos/blocks.h` | The standard function blocks: timers, counters, edges, latches |

The simulator already uses both (`docs/decisions/0022-one-common-form.md`). They are plain
C++17 headers without memory allocation or exceptions, so that they fit a small controller.
The scan and the I/O come with code generation.

Everything here is under the [Apache License 2.0](LICENSE), not the GPL that covers the
rest of the repository. That is what lets people keep their machine programs to
themselves. `docs/decisions/0021-licenses.md` explains why.

So that it stays true:

* Do not copy code from the compiler or the application into this folder.
* Do not use a library here unless its license also lets the user's program stay closed.
