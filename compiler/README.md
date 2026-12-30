# Atropos Compiler

This is the ladder front end. It reads `.atp` source, reports mistakes, and can
print the syntax tree. It does not generate code yet.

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
```

The program is `build/atroposc`, or `build\atroposc.exe` on Windows.

The exit code is 0 for success, 1 for errors in the source, and 2 for a bad
command line or an unreadable file. Warnings do not affect it.

## How the code is laid out

Source text passes through these in order:

| File | Job |
|---|---|
| `lexer` | Splits text into tokens: names, numbers, times, symbols |
| `parser` | Builds the syntax tree from the tokens |
| `check` | Checks block inputs, duplicate names, and left-rail blocks |
| `ast_json` | Prints the tree |

`ast.h` defines the tree and is the best place to start reading. `catalog` lists
the standard function blocks and their pins. `diagnostic` holds the messages.

`parseExpression` in `parser.cpp` is where power-flow binding happens.

## Not checked yet

There is no way to declare a variable yet, so the compiler cannot find a
misspelled tag, a type mismatch, or a coil written from two rungs. Structured
Text, FBD, and SFC bodies are reported as errors and skipped.

## Adding a test

Add a line to a file under `tests/`. If the line should produce a diagnostic, end
it with a marker:

```text
RUNG OldLatch  A -> HeaterFault(L);  //! ATP0216
```

The test fails if that diagnostic is missing, or if any unmarked one appears.
Diagnostic IDs are provisional until the numbering is specified.
