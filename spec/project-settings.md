# Atropos Project Settings Specification

**Document status:** Working draft. The file is read and checked; nothing runs yet.
**Specification version:** 0.1

## 1. Scope

This document defines the settings that change how a program behaves, and the file that
holds them.

Settings that only affect a tool, such as the size of the text in an editor, do not
belong here.

## 2. The File

Settings are in a text file named `atropos.project`:

```text
# How the program behaves
[execution]
integer_overflow = wrap
```

* It applies to the source files in its folder and in every folder below. If there is
  another `atropos.project` closer to a source file, only the closer one applies.
* The file is optional, and so is every setting in it. A setting that is missing has its
  default value.
* `#` starts a comment. Case is not significant.
* An unknown setting or value is an error. Otherwise, a spelling mistake would leave the
  default in place without anyone noticing.

The file belongs in version control with the source, because changing it changes what the
program does.

## 3. Settings

### `[execution]`

**`integer_overflow`** is what happens when a whole number goes past the end of its type,
as in adding 1 to an `INT` of 32767. It applies to arithmetic and to conversions, in every
language.

| Value | Result of 32767 + 1 | Fault |
|---|---|---|
| `wrap` (default) | -32768 | Recorded, and the program keeps running |
| `hold` | 32767 | Recorded, and the program keeps running |
| `fault` | None | The program stops (`execution-model.md` §16) |

Division by zero is always a fault and has no setting, because there is no result to
continue with.
