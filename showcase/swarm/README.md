# Swarm

A small top-down shooter: waves of enemies from one side of the arena chase the player, a bullet that meets one scores, a touch costs a life, and with three lost the game is over. Its rules are a game on their own, played by an agent as a person plays.

![The first wave closing in from the east](media/arena.png)

| Package | What |
|---|---|
| [headless](headless) (`showcase.swarm.headless`) | the rules and the game as `meng.runtime` plays it; no omui |
| [window](window) (`showcase.swarm.window`) | `swarm` (keys, pointer or a gamepad) and `swarm-play`, the game over lines |

```sh
echo '{"op":"world.state"}' | swarm-play run --session game.jsonl    # the controls, each with the world.act that holds it
mcpp test -p showcase.swarm.headless
mcpp test -p showcase.swarm.window
```

The arena, waves and what the engine lacks are in [docs/works.md](../docs/works.md). The game was made by one agent session from one prompt, in nine minutes, with no person in between: [dev-story.md](dev-story.md).

## Agent surface

The subject is the runtime's (`world`, `meng.world@0.1`): `world.observe`, `world.act`, `world.step`, `world.seek`, `world.branch`, `world.state`. `subjects`, `describe` and `find` need nothing known beforehand; the agent contract's suite runs on the game.

## Experimental

- **Target**: a game an agent makes from one prompt on the engine, as good as one made by hand (T2.8).
- **Now**: the rules, the runtime, the program over lines, and a window that draws the arena (`swarm::picture`) and is played by a person; the one-prompt run took 538 s and 55 turns.
- **Gap**: no sound, one arena, no aiming with a gamepad's right stick (the gun keeps where the pointer last pointed); the prompt not yet run on another engine side by side.
- **Limits**: one player; the arena drawn on the CPU from the state each frame.
- **Graduation to preview**: sound from the game's events (as Kiln's), the gamepad's aim, and the side-by-side run.
