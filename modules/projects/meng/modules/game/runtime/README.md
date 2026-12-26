# meng.runtime

A game running on its own: its steps on a timeline, an agent player's lane, and the game as a subject, without omui. [meng.ui](../ui) shows and plays the same game in an interface. Detail: [game](../../../docs/game.md).

```cpp
import meng.runtime;

meng::runtime::Runtime<Play> game(initial);          // Play: State, Input, step, checksum, observe, play, over
while (!game.over()) game.step(input);
```

Features: `lines` (a whole program answering JSON request lines), `world` (a directory of world documents played as the subject `world`), `net` (rollback, below).

## Edges

A game is plain data copied whole; a game that cannot be is not `Playable`. The `human` tier is shown what a person is. Causes and history are not the game's own: a kernel's subject beside it gives them.

## Agent surface

Subject `world` (`meng.world@0.1`): steps numbered from 0. Observation: `world.state`, `world.observe` on the tier. Operations: `world.act` (the actions a person has, after the tier's reaction), `step`, `seek`; `world.branch` previews. Authority: the tier, then openas. Seats, lockstep and turns, and `world.replay`. Catalog: [world.ops.xdef.ts](world.ops.xdef.ts), order of use [world.ops.md](src/world.ops.md).

## Rollback netcode (feature `net`, experimental)

`meng.net`: two peers, each running the whole game and sending only inputs, predicting, restoring and replaying on a difference, independent of the transport.

## Experimental

- **Target**: rollback netcode any deterministic game uses as is, over any transport.
- **Now**: the session (prediction, restore and replay) with its tests; no transport.
- **Gap**: no transport and no match between two machines; gongfu its one intended consumer.
- **Graduation to preview**: a transport, and two processes playing a whole match to the same checksum.
- **Agent surface**: owed: a match's rollbacks as branches, a desync located to its step and channel.

`mcpp test -p meng.runtime`: tiers, branch, seek, the same bits, seats, a world played; `net_test` holds two peers to an offline run.
