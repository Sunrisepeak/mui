# The game layer

A game is the engine's: its world, fixed steps, rules and scenes. It runs without omui (a server, a thousand playtests, CI), and every pixel is mrender's. Only the bridge `meng.ui` knows omui.

## Runtime

A game gives a plain-data `State` and `Input`, `step`, `steps_per_second`, `checksum`, what a player is shown (`observe`), what an agent's actions mean (`play`) and `over`. `meng::runtime::Runtime<Play>` keeps it on a timeline; the same requests at the same frames give the same bits, and an agent's actions are recorded as a person's are.

```cpp
import meng.runtime;
meng::runtime::Runtime<Play> game(initial);          // stepped by the agent that plays it
meng::agent::Endpoint endpoint({.name = "breakout", .interface_name = "meng.world@0.1", .session = [&] {
    return std::make_unique<meng::agent::SubjectSession>(std::vector<meng::agent::Subject*>{&game}); }});
endpoint.start();
while (!game.over()) endpoint.pump();
```

The game is the subject `world` ([catalog](../modules/game/runtime/world.ops.xdef.ts), [order of use](../modules/game/runtime/src/world.ops.md)).

| Aspect | |
|---|---|
| State and observation | `world.state` (frame, hash, whether over, frames sought within); `world.observe` is what a player on the tier is shown |
| Control | `world.act`: the same actions a person has, decided on a frame `seen`, effective no sooner than the tier's reaction and no more often than it allows, and held like keys |
| Time | `world.step` (an owner's clock refuses it), `world.seek` within the history; `watch` and `every` read one place of the view as steps go by |
| Preview | `world.branch`: what would be some steps ahead given actions now and `then` later ones; the game untouched |
| Causes and history | Not the game's own: a kernel's subject put beside it in the session follows the game's time (`Runtime::tell`) |
| Authority | The tier's reaction, actions a second and view; every operation is decided by openas first |
| Seats and pace | A game offers seats (a place, a view, a tier, who may sit); `live`, `lockstep` or `turns`; `world.inputs` keeps every action with who gave it and `world.replay` reproduces the game |
| What the game says | `controls` and `tasks` as static data: listed by `world.state`, found by `find`, shown by `describe` |

With the `world` feature (`meng.runtime.world`), a directory of world documents is the subject `world` (`meng.world@1`): designed through [dynamics](dynamics.md)' design service and played at the same addresses, each entity's seat, its behaviour while the seat is empty, emitters of particles and assets resolved by its host; [world.play.ops.xdef.ts](../modules/game/runtime/world.play.ops.xdef.ts). With `lines`, `play_over_lines` is a game's whole program: a JSON request a line in, records out.

## Rollback (feature `net`, experimental)

`meng.net` is rollback for two peers, independent of the transport. A game is anything that plays a frame from both players' inputs, saves and restores by copy and checksums. Each peer sends only inputs, predicts the other's, restores and replays on a difference; `delay` and `max_rollback` set the reach; messages carry every unacknowledged input and, every so often, a checksum, so `desync()` names the first frame the peers disagree on. No transport: [net_test](../modules/game/runtime/tests/net_test.cpp) plays a match on two peers over simulated links and holds both to the bytes of an offline run.

## Playtest

`meng.playtest` plays a game by trying ahead: a player shown what a person is shown, who tries a thing on a branch before doing it. A game gives a table (view, vitals, ways forward, tools, aims); the player backs off when hurt, takes the way that gets furthest, tries tools cheapest first where blocked, waits where waiting is cheap, and stops having won, lost or stuck, saying where and why. It observes only, on the session's tier. One direction of progress; a policy, not a planner.

## World and input

- `meng.world`: entities and components in fixed columns of plain data, deterministic order; a snapshot is one copy. `Chunked` keeps archetypes in chunks of 64 shared between copies until written, and `changed_since` says what two branches do not share.
- `meng.input`: keys, gamepads and the pointer bound to a game's actions, sampled once a frame as plain data, with a text form.

## Navigation

`meng.nav` builds a tiled navigation mesh from a ground's triangles for one size of walker, paths across it and crowds walking it, with obstacles and links: Recast and Detour under a contract that the mesh, obstacles, links and walkers are one world that saves, restores and branches to the same bits. It is a subject (`nav`, `meng.nav@0.1`; [catalog](../modules/game/nav/nav.ops.xdef.ts)). Against Detour's own: the meshes are the same, the crowd is a value, and an obstacle rebuilds the tiles it touches with Recast where DetourTileCache would be cheaper for many moving ones.

## The bridge

`meng.ui`'s component `meng.ui.game` holds the same `Runtime`, steps it on the interface's clock and gives it the person's input; a game says only its picture and bindings, and what was played is recorded and replayed with no window. `Viewport` is the node of the UI tree where a world is: it says which subject it shows, takes the pointer for look when asked, and answers `ui.drew` with what the world has at a pixel. A picture is pixels, or a texture on the host's device where there is one. Not yet: drawing on the host's own device with no copy, and the Web and Android hosts.

![A headless interface frame with a floor and a ball drawn by the mesh reference](../modules/game/ui/media/viewport.png)
