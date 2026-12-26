# showcase.widget_breakout

《组件打砖块：闹鬼的设置》: the Settings panel is haunted, and every control works. A breakout whose bricks are real openmui components: a switch the ball flips is flipped, and the semantic tree says so.

![Room 1, played by the bot that understands the machine: the first shot flips the switch, the shield slides open, the core shuts down](media/room-1.webp)

![A beam along the top row breaks the dam](media/room-2-beam.png) ![Through the cloud: the chamber of files](media/room-3-breakthrough.png)

![The X-ray in the dark room](media/room-4-x-ray.png) ![Between rooms: two contraptions, one casing open](media/between-rooms.png)

```sh
mcpp run -p showcase.widget_breakout
mcpp test -p showcase.widget_breakout
```

| Package | What |
|---|---|
| `showcase.widget_breakout` (here) | the field over a room's real components, the rooms as data, the copilot, the contraption scripts, the sounds and the look of play |
| [headless](headless) | the game on its own: the simulation as `meng.runtime` plays it, with no omui |
| [headless/src/sim](headless/src/sim) | the deterministic simulation: balls with spin, circuits, beams, kickers, cores, chains; rewindable |

Five short rooms, three balls, and a ghost in the panel whose eyes follow the ball. A contraption's TypeScript can be opened, changed and reloaded. The rooms, controls and sound are in [docs/works.md](../docs/works.md); how it was made is in [dev-story.md](dev-story.md). The tests play every room with a planning bot and a catching bot: every room can be cleared, and understanding the machine pays.

## Agent surface

The field's actions (`launch`, `aim`, `move_to`, `step`, `rewind`, `order`, `choose`; [contract](contract/field.contract.xdef.ts)) and the agent player's `field.observe` and `field.play` under its tiers ([catalog](breakout.ops.xdef.ts)); the semantic tree says each brick's role and state. On its own it is the runtime's `world` subject.
