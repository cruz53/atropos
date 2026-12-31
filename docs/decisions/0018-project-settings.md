# 0018: Project settings are kept in a text file

**Status:** Proposed
**Date:** 2026-12-30
**Specified in:** `spec/project-settings.md`

## Context

Some behavior, starting with integer overflow, has no single right answer. It should be a
choice for each project. The choice changes what a program does, so it must be as visible
as the source.

## Decision

Keep these settings in `atropos.project`, a short text file next to the source. The
settings page of the application edits this file. Settings that only affect the
application are kept for each user instead.

An unknown setting is an error.

## Consequences

- A change in behavior shows as a diff and can be reviewed.
- Everyone who opens the project gets the same behavior.
- The meaning of a source file depends on one other file. The log says which file and
  which value were used.
- New settings must have a default that keeps existing projects unchanged.
