# showcase.swarm.window

Swarm in a window and over lines (native systems only). The arena is drawn from the state alone (`swarm::picture::draw`), as a display list.

```sh
mcpp run -p showcase.swarm.window -- --seed 2 --record run.log
echo '{"op":"world.state"}' | swarm-play run --session game.jsonl
echo '{"op":"world.act","buttons":[0],"pointer":[1,0.5]}
{"op":"world.step","steps":600}
{"op":"world.observe"}' | swarm-play run --session game.jsonl
```

- `swarm [--seed N] [--record FILE]`: W A S D or arrows move, the pointer aims, left button or Space shoots; or a gamepad (left stick moves, A shoots). A recording plays with no window as the same bits.
- `swarm-play run [--session FILE] [--tier human|assist] [--actor ACTOR] [--seed N]`: a JSON request a line in, the records of its answer out. With a session file the game goes on where the file left it. Exit 0 done, 1 a request failed, 2 a wrong command.
- The gamepad's right stick does not aim; there is no sound.

`mcpp test -p showcase.swarm.window` reads the picture back, plays by keys, pointer and gamepad, and runs `swarm-play` twice on one session file.

The work is [Swarm](../README.md).
