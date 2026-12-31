# Atropos Development Environment

A desktop application that shows ladder source as text and as a drawing, side by
side. The text is the program. The drawing is worked out from it every time it
changes, and no layout is stored.

## Build

You need the tools in [compiler/README.md](../compiler/README.md). From the
repository root:

```text
cmake --preset gui
cmake --build --preset gui
```

The first build downloads the wxWidgets source (about 34 MB) and compiles it, which
takes several minutes. Later builds compile only what changed. The program is
`build-gui\gui\atropos.exe` on Windows, a single file that needs no installation.
On Linux it is `build-gui/gui/atropos`, and the GTK 3 development package is
required.

## Use

| To | Do this |
|---|---|
| Open a file | **Open**, or drop it on the window, or pass it on the command line |
| Find a rung's text | Click the rung in the drawing |
| Find a rung's drawing | Click its text; the rung is highlighted |
| Go to a mistake | Double-click it under **Problems** |
| Compile | **Compile**, or F7. The result goes to **Log** |
| Resize the drawing | Ctrl and the mouse wheel over the drawing |

Problems update as you type. A rung with a syntax error keeps its place and says so
until it is fixed.

Compiling checks the program. It does not build anything that runs yet, because the
compiler does not generate code yet.

## How the code is laid out

| File | Job |
|---|---|
| `src/main_frame` | The window: menus, files, problems, log |
| `src/source_editor` | The text side |
| `src/ladder_canvas` | The drawing side: paints, scrolls, zooms |
| `src/theme.h` | Every color. The application is dark; change it here |
| `../view/src/ladder_picture` | Decides where every wire and contact goes |

`ladder_picture` does not use wxWidgets. The tests treat its drawings as circuits and
check that they conduct exactly when the logic says they should.

## Not supported yet

The drawing cannot be edited. Comments are not shown in it.
