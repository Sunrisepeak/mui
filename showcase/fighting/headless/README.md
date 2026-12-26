# showcase.fighting.headless

The fight on its own: a match of the work's fighters, the seat's player on the left and `gongfu.ai`'s computer on the right, as `meng.runtime` plays it, with no omui in the program.

```cpp
import showcase.fighting.headless;

fighting::Standalone game(*fighting::start("ni", "mo"));
meng::agent::SubjectSession session({&game});   // world.observe, world.act, world.step, world.branch
```

- `start(left, right, seed)`, `step`, `checksum`, `over`, `observe(state, full)`; `names()` gives the fighters.
- The state is plain data (the match, the computer's memory and random stream), so a copy is a branch and a seek replays bit for bit.
- The seat's actions are a pad: the two axes are the stick, buttons 0 to 5 the punches and kicks (`world.state` names them).
- The person's view holds the clock, each fighter's health, place, state, whether it can act and its reach. The full view adds speeds, stun and posture.
- An agent on the person's tier reacts in a fifth of a second and takes ten actions a second.

It is labelled with the fighting game, whose [README](../README.md) states the target and the gap.

`mcpp test -p showcase.fighting.headless` plays whole rounds (the computer against a fixed play, an agent through requests alone), holds determinism, sends the game's tasks as written and runs the agent contract.

## Agent surface

The subject is the runtime's `world`: observation, `world.act` and `world.step` as operations, a `world.branch` as the preview, the person's tier as the authority.
