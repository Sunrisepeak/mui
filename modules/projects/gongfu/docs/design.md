# gongfu: design

[中文](design.zh.md)

## The problem

A fighting game is decided frame by frame: the same inputs must give the same frames on two machines, a late input must be corrected without anyone seeing it, and a character is data that a designer edits far more often than code. Engines that keep state in objects and floating-point physics, and that write characters as scripts, make all three hard.

## The model

```text
fighters and systems (files)        looks (files)
        │ compile (checked)              │
        ▼                                ▼
  Fighter, SystemDef ──▶ Match ──▶ State + events ──▶ present2d (a pure function)
                          ▲  │                    └──▶ training, ai, sound
                 Pad, Pad ┘  └── save: one copy; restore; checksum
```

## Core contracts

| Contract | What it holds | Where |
|---|---|---|
| A frame | two pads in, one frame of state and events out | `gongfu::Match` in [src](../src) |
| Rollback | the state is plain data, a save is one copy, a replay gives the same bytes | [gongfu_test](../tests/gongfu_test.cpp) |
| Data | every problem at its move, field, line and column; `compile` accepts no other | `gongfu.data`, [rules_test](../tests/rules_test.cpp) |
| Balance | bots play every pair; the roster is held to gates | [studio](../apps/gongfu-studio) |

## Decisions

**Fixed point, Q16.16, a frame of 1/60 s.** Float arithmetic differs between compilers and machines. Not taken: floats with strict flags.

**The state is one block without padding.** Saving is a copy and comparing is a hash. Not taken: state spread over objects with a custom serialiser.

**Characters are data, compiled.** A move's frames, boxes and effects are numbers in files; the program carries them as a module partition, and a stale bake fails the build. Not taken: scripts per character; sampling animation at run time.

**The core knows no device, picture or engine.** It depends on the standard library alone, so it can be used anywhere, including a server. Drawing, sound and training read it from outside. Not taken: a core built on meng or omui.

**Drawing is a pure function of the state and its events.** A picture after a rollback is the picture before it. Not taken: particle systems with their own state.

**An agent plays with the pad.** A match is a game on meng's runtime at a person's tier; an agent sends the same pads and sees what a person sees. Making fighters is the catalog of `gongfu-studio`.

## What bounds it

One playfield, a flat floor between two walls; drawing is 2D; there is no network transport, so no remote opponent; presentation is behind Street Fighter 6 side by side ([status](status.md)).
