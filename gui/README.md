# Atropos Development Environment

A desktop application that shows source as text and as a drawing, side by side. The
text is the program, and the drawing is worked out from it every time it changes.

Ladder Diagram, Function Block Diagram, and Sequential Function Chart are drawn. A file
with only Structured Text gets the whole width, because it has no drawing.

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
| Open files | **Open**, or drop them on the window, or pass them on the command line. Each gets a tab. |
| Start from an example | **File > New From Example** |
| See everything a language has | The **Commands** pane on the right. F4 hides and shows it. |
| Add a command | Drag it from the pane into the text or the drawing, or double-click it. The part to fill in is selected. |
| Set up the hardware | **File > New Hardware File**, and choose the controller. Its links are suggestions: check them, then remove the `//`. |
| Find out what something does | Rest the mouse on it, in the pane, the text, or the drawing |
| Change tabs | Click one, or Ctrl+PgDn and Ctrl+PgUp. Ctrl+W closes it. |
| Find the text of something drawn | Click it in the drawing |
| Find the drawing of some text | Click the text; its rung, box, or step is highlighted |
| Move an FBD box | Drag it. **View > Place All Boxes Automatically** puts them all back. |
| Go to a mistake | Double-click it under **Problems** |
| Compile | **Compile**, or F7. The result goes to **Log**. |
| Make code for the controller | Save the hardware file, and press F7 in its tab. See below. |
| Run a program without hardware | **Simulate**, or F5. See below. |
| Resize the drawing | Ctrl and the mouse wheel over the drawing |
| Change settings | **Settings**, or Ctrl+, |

Problems update as you type. A part with a syntax error is not drawn until it is fixed.

Compiling a program checks it. Compiling a hardware file also writes C++ for the
controller, so far only for the Arduino UNO Q.

## Put it on an Arduino UNO Q

This needs `arduino-cli`, with the board and one library that every sketch for it needs:

```text
arduino-cli core update-index
arduino-cli core install arduino:zephyr
arduino-cli lib install Arduino_RouterBridge
```

The log then shows the two commands that build and load the code. **The program starts as
soon as it is loaded**, so check first what the outputs are connected to. The pins take
3.3 V, not 24 V and not 5 V. `spec/code-generation.md` explains the lights.

## Simulate

F5 runs the program in the application, and F5 again stops it. From a program file, only
that file runs. From a hardware file, everything in its `TASK` runs, with its inputs and
outputs.

| To | Do this |
|---|---|
| See what is on | Look at the drawing: whatever has power is green and thicker |
| See why a chart does not move | A `RESET`, `CLEAR`, or `HOLD` that keeps it from moving is amber. A transition is bright when it is about to fire, and dim when its condition is TRUE but it has to wait. |
| Turn a contact on or off | Double-click it. If it follows an input, that input changes. |
| Change a number | Double-click it in the drawing, or under **Variables** |
| Hold a value whatever the program does | Right-click it under **Variables** and choose Force |
| See a value in the text | Rest the mouse on the name |
| Pause, and go on | F6 |
| Run a single scan | F10 |
| See what happens when a device fails | Double-click its `OK` under **Variables** |

The text cannot be changed while it runs. A fault that stops the program is written to the
log, and the caret goes to the line. `spec/simulation.md` says what a simulation can and
cannot show.

## Files it writes

| File | Contents |
|---|---|
| `Name.atp` | The program. Written only when you save. |
| `Name.atp.layout` | Where FBD boxes were moved to. Written as soon as you move one, and never affects the program. Deleting it is safe. |
| `Name.hardware` | The controller and its I/O (`spec/hardware.md`). Written only when you save. |
| `atropos.project` | Settings that change how the program behaves (`spec/project-settings.md`). Written by the Execution page of Settings. |

The size of the text is kept for each user, not with the project.

## How the code is laid out

| File | Job |
|---|---|
| `src/main_frame` | The window: menus, tabs, problems, log |
| `src/document` | One open file: loads, saves, and checks it |
| `src/source_editor` | The text side |
| `src/drawing_canvas` | The drawing side: paints, scrolls, zooms, moves boxes |
| `src/command_pane` | The list of commands |
| `src/command_drop` | Dragging commands, and files from the desktop |
| `src/shape_painter` | Paints the symbols in drawings and icons |
| `src/settings_dialog` | The settings window |
| `src/simulator` | Runs a simulation in real time |
| `src/variables_pane` | The Variables tab |
| `src/files` | Reading and writing files |
| `src/examples.h` | The programs under New From Example |
| `src/theme.h` | Every color. The application is dark; change it here |
| `../view/src/draw_*` | Decide where everything goes in a drawing |
| `../view/src/drop` | Decides what a drop on the drawing does to the text |
| `../view/src/commands` | Describes every command: icon, explanation, and text to insert. To add or reword one, change it here. |

The `view` library does not use wxWidgets. The tests treat ladder and FBD drawings as
circuits, and check that they do what the source says. They also insert every command and
check that the result is correct source.

## Not supported yet

In a drawing, commands can be added and FBD boxes can be moved. Everything else, such as
deleting, is done in the text. Comments are not shown
in it.
