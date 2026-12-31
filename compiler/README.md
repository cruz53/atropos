# Atropos Compiler

This is the front end. It reads `.atp` source in Ladder Diagram, Structured Text,
Function Block Diagram, and Sequential Function Chart, reports mistakes, and can
print the syntax tree. The simulator and the C++ generator are in `engine/`.

## Build

You need CMake 3.21 or later, Ninja, and Clang 9 or later. There are no other
dependencies. From the repository root:

```text
cmake --preset clang
cmake --build --preset clang
ctest --preset clang
```

**On Windows**, use the `llvm-mingw` build of Clang. It includes its own headers
and libraries. The standard LLVM installer does not, and needs Visual Studio.

```text
winget install -e --id MartinStorsjo.LLVM-MinGW.UCRT
winget install -e --id Ninja-build.Ninja
```

Open a new terminal afterwards. `clang++ --version` should show a target ending in
`windows-gnu`. If it ends in `windows-msvc`, a different Clang is first on `PATH`.

## Use

```text
atroposc check FILE    report errors and warnings
atroposc ast FILE      print the syntax tree as JSON
atroposc hardware TARGET FOLDER
                       print a hardware file for the programs in a folder
atroposc build FILE.hardware
                       write C++ for the controller, and print the folder it is in
```

The program is `build/atroposc`, or `build\atroposc.exe` on Windows.

FILE is a program (`.atp`) or a hardware file (`.hardware`). A hardware file is checked
against every program in its folder.

The nearest `atropos.project` file, in the folder of FILE or above, is checked too
(`spec/project-settings.md`).

The exit code is 0 for success, 1 for errors in the source or the settings, and 2 for
a bad command line or an unreadable file. Warnings do not affect it.

## How the code is laid out

Source text passes through these in order:

| File | Job |
|---|---|
| `lexer` | Splits text into tokens: names, numbers, times, symbols |
| `parser` | Builds the syntax tree from the tokens. One more file for each language: `parser_st`, `parser_fbd`, `parser_sfc` |
| `symbols` | Records the declared variables and finds what a name refers to |
| `check` | Checks types, block inputs, and names, and warns about likely mistakes. One file for each language: `check_ladder`, `check_st`, `check_fbd`, `check_sfc` |
| `semantics` | The checks that the languages share |
| `ast_json` | Prints the tree |

`ast.h` defines the tree and is the best place to start reading. `types` lists the
elementary types and conversions. `catalog` lists the standard function blocks and
their pins, and `functions` the standard functions. `hardware` reads and checks hardware
files, lists the controllers, and writes the templates; `modules` lists the I/O modules that
are known by part number; `project` finds the programs beside
one. `settings` reads and changes
`atropos.project`. `diagnostic` collects the messages.

`parseExpression` in `parser.cpp` is where power-flow binding happens.

`engine/` uses the checked tree:

| File | Job |
|---|---|
| `ir.h` | The common form that every Program is turned into (`docs/decisions/0022-one-common-form.md`) |
| `lower` | Turns the tree into it |
| `machine` | Runs it, one scan at a time |
| `simulation` | A whole project: the task, the I/O, and the values to watch |
| `generate` | Writes it as C++ instead (`spec/code-generation.md`) |

## Not supported yet

Global, retained, and constant variables, arrays, strings, and user-defined types and
blocks are not defined yet. `spec/type-system.md` §7 has the full list. `RETURN` is
reported as not supported.

## Adding a controller

Add it to the table in `hardwareTargets()` in `hardware.cpp`. The application, the
templates, and the tests pick it up from there.

## Adding an I/O module

Add it to the table in `modules.cpp`, with a public source for the number of channels.

## Adding a test

Add a line to a file under `tests/`. If the line should produce a diagnostic, end
it with a marker:

```text
RUNG OldLatch  A -> HeaterFault(L);  //! ATP0216
```

A line may list several IDs. The test fails if that diagnostic is missing, or if any unmarked one appears.
Diagnostic IDs are provisional until the numbering is specified.

To test how something runs, add a file to `tests/simulation/`, with lines such as:

```text
//? set StartPB = TRUE
//? run T#100ms
//? expect MotorRun = TRUE
```

`tests/test_simulation.cpp` lists all the commands.

Every program in `tests/simulation/` and `tests/conformance/` is also made into C++ and
compared with the simulator. That is the second test that `ctest` runs. The test itself is
one C++ file, `build/code_test/code_test.cpp`, so it can be compiled for another processor
and run there too.
