# 0023: I/O modules are known by part number, and device files come from the user

**Status:** Proposed
**Date:** 2026-12-30
**Specified in:** `spec/hardware.md` sections 4.4 and 4.7

## Context

A rack holds many kinds of modules. Typing the channel count of each invites mistakes.
Makers also publish device files, such as EDS and ESI, that describe their hardware.

A device file belongs to one network. An EDS describes a device to an EtherNet/IP or
CANopen master, for example. Atropos does not speak those networks yet, and a controller
that has its own modules attached does not use them for that.

## Decision

- `PART` names a module by its part number. If the compiler knows the part, it fills in the
  number of channels and checks the rest. The list starts with the Weidmüller u-remote
  modules.
- The list holds only names, kinds, and channel counts, which are facts from public
  catalogs. Nothing is copied from a maker's device files.
- Device files will be read when support for their network is added. The user supplies the
  file, from the maker. The project does not ship them.

## Consequences

- A wrong part or count is found before anything is wired to it.
- The list has to be kept up to date. A part that is not in it still works, with `CHANNELS`
  written out.
- Adding another maker means adding rows to a table.
