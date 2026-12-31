# Atropos Runtime

This folder is for the code that becomes part of a user's machine program: the scan, the
timers, and the I/O for each kind of controller. There is nothing in it yet.

Everything here is under the [Apache License 2.0](LICENSE), not the GPL that covers the
rest of the repository. That is what lets people keep their machine programs to
themselves. `docs/decisions/0021-licenses.md` explains why.

So that it stays true:

* Do not copy code from the compiler or the application into this folder.
* Do not use a library here unless its license also lets the user's program stay closed.
