# 0014: Desktop application built with wxWidgets

**Status:** Proposed
**Date:** 2026-12-30
**Specified in:** `spec/language.md` §12

## Context

Controls engineers read ladder as a picture. The project needs a way to see the
drawing beside the text, and to compile without leaving it. The build must work with
CMake and Clang alone, with no Visual Studio.

## Decision

A separate, optional desktop application links the compiler as a library. It is
written in C++ with wxWidgets 3.4, which is built from source as part of the first
build. The code that works out ladder drawings is its own library with no GUI
dependency.

## Consequences

- The compiler and command line do not depend on the application.
- One toolchain builds everything, and the Windows program is a single file.
- The application is dark. wxWidgets 3.4 is the first stable series that can also make
  Windows menus, title bars, and scroll bars dark.
- The first build is slow and needs an internet connection.
- The drawing is read-only. Editing it needs a source formatter and a syntax tree
  that keeps comments, and neither exists yet.

Alternative considered: Qt. Its prebuilt Windows libraries are for Visual Studio and
GCC, so using it with this project's Clang would mean building Qt from source.
