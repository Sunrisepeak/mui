# meng.playtest

A game played by trying ahead: a player that is shown what a person is shown and does what a person can, and tries a thing on a branch before doing it. Any game on [meng.runtime](../runtime) can be given it. Detail: [game](../../../docs/game.md).

```cpp
import meng.playtest;

meng::playtest::Hands hands(session);                  // a session holding the game's `world`
const meng::playtest::Report report = meng::playtest::play(hands, game);
// report.won, or report.why: where it is stuck, at which frame; report.log: each thing done
```

A game gives a table (`Game`): how to read a view, the ways forward and back, the tools and aims to try where blocked, and words for the report; `Policy` holds the player's numbers. A turn takes the first that applies: back off when hurt, take the way that gets furthest unharmed, try tools on a branch cheapest first, wait where waiting is cheap, stop having won, lost or stuck.

## Edges

One direction of progress, a number. A policy, not a planner: it does not combine tools. A game's table is code.

## Agent surface

A consumer of one, not a subject: part of `meng.runtime`'s surface. It asks `world.observe`, `act`, `step` and `branch` on the session's tier, keeps no game state, and reads nothing a person is not shown; every choice is branched before it is made, and `Report::log` says why each was made.

`tests/playtest_test.cpp`: a corridor with a door and a fire, the same play twice line for line, stuck reported with what was tried. Kiln's playtest is this player with Kiln's table.
