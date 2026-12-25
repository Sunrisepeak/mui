# meng: design

[中文](design.zh.md)

## The problem

A game engine built for one person at a window makes its automation an afterthought: a world that cannot be copied, rules written as scripts per material and per work, a simulation that differs between machines, and an agent that plays by looking at pixels. meng starts from the other end. A world is data that can be copied and run again. What happens in it follows from laws over properties. A person and an agent have the same actions and the same means of looking.

## The model

```text
apps and compositions   meng · meng-inspector · meng.audition
game layer              world · runtime · playtest · input · nav · ui ──▶ omui
                        runs headless; ui is the one package that knows omui
media kernels           audio · video                (may use hanim)
hanim                   (may use the simulation kernels)
simulation kernels      matter · cellular · dynamics · field · particles
                        no game layer, no omui
foundation              mlibs · magent · mrender
```

A dependency points down only. The simulation kernels may be used by hanim and omui. The game layer is engine above the interface: it runs without omui, and `meng.ui` is the bridge that shows and plays a game inside it. Every pixel is mrender's; windows, input devices and the interface are omui's.

## Core contracts

| Contract | What it holds | Where |
|---|---|---|
| Reference step of matter | one step's arithmetic: every carrier gives these bits or is wrong | [meng.matter](../modules/kernel/matter/CONTRACT.md) |
| Carrier conformance | a lattice or other carrier compared with the reference after every step | [meng.matter.cts](../modules/kernel/matter/cts) |
| Integer cellular rules | the descriptor words and what CPU and device compute from them | [meng.cellular](../modules/kernel/cellular/CONTRACT.md) |
| Rigid families | fixed steps, stable ids, save, restore and branch | [meng.dynamics.cts](../modules/kernel/dynamics) |
| A game | plain-data state, a step, a checksum, what a player sees | [meng.runtime](../modules/game/runtime) |
| An agent's subject | a catalog of operations; observe, act, step, seek, branch; authority decided first | `meng.agent` and each package's `*.ops.xdef.ts` |
| Sample clock | which value a sample hears | [meng.audio.timeline](../modules/kernel/audio/timeline/CONTRACT.md) |

## Decisions

**Laws read properties, never names.** A law says when and what changes in terms of properties, channels and neighbours; a material is a row. A new material takes part in everything by its rows, and a new world law is data. Not taken: scripts per material, and tables of which pair reacts with which, which grow with the square of the materials.

**Authoritative state is whole numbers.** Matter and the lattice use unsigned 32-bit values with saturating sums; audio and video are deterministic mixes and integer timing. A device's result is authoritative only where it is bit for bit the CPU's. Not taken: floating-point device simulation as the truth, which differs between vendors and drivers.

**A world is a value.** Copying it forks it; restoring and running again gives the same bits. Replay, rollback, an agent's preview and a designer's alternatives are all this one property. Not taken: an entity store on the heap, whose snapshot is copied piece by piece.

**Strong independent solvers under our contract.** Rigid bodies are Box2D and Jolt, navigation is Recast and Detour, reached through `mwrap`; the contract (fixed steps, stable ids, save, restore, branch to the same bits) is meng's and is checked by a suite. Not taken: a solver of our own where an existing one passes.

**The game runs without an interface.** A server, a test run of a thousand games and CI step the same game as a window does. Not taken: a game loop owned by the interface.

**Agents are players and developers.** The actions a person has are the actions an agent has, under a declared tier (reaction time, actions a second, what is visible); every operation of a subject is decided by openas first. A branch lets an agent try a move before it makes it. Not taken: a separate privileged bot interface, or play from screenshots.

## What bounds it

- Frame-rate figures are measured on a desktop discrete GPU; integrated GPUs and mobile devices are unverified ([status](status.md)).
- The air and particles run on the CPU only, at coarse grid and single-thread limits.
- Rollback netcode has no transport.
- Experimental parts (the air as a carrier, particles as matter, rollback, the total entry, the audition) carry their target and gap in their READMEs; nothing preview or stable depends on them.
