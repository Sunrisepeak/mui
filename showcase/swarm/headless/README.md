# showcase.swarm.headless

Swarm's rules as a game `meng.runtime` plays: a pure function of the state and each step's actions at 120 steps a second, with no omui.

```cpp
import showcase.swarm.headless;

swarm::Standalone game(swarm::start(), {.keep = 600});
meng::agent::SubjectSession session({&game});   // world.observe, world.act, world.step, world.branch
```

- The player moves with two axes, aims with the pointer and shoots with button 0; the game names its controls `left`, `right`, `up`, `down`, `shoot`, `aim` and gives three tasks to begin with.
- The state is plain data (one block of entities from `meng.world`, the player, the wave, a random stream), so a copy is a branch, a timeline rewinds it and its checksum is the same for the same play.
- It builds for the Web too. It draws nothing and has no sound.

`mcpp test -p showcase.swarm.headless` holds determinism, a seek back, a hit, a loss, each task as written, a player that clears waves and the agent contract.

## Agent surface

The subject is the runtime's `world`: observation with a legend of its names, `world.act` and `world.step` as operations, `world.branch` as the preview, the tier as the authority.

The label and what it lacks are the work's: see [Swarm](../README.md).
