# Glade

A pocket valley of matter (a stream with a footbridge, grass on both banks, a campfire, a wooden crate, a block of ice) that a person or an agent pokes with a few verbs, and that answers by the laws.

Its puzzles are problems the environment solves: set the crate across the stream alight without crossing it, light the campfire after the rain, melt the ice. Every answer can be asked why.

| Part | What |
|---|---|
| [headless](headless) (`showcase.glade.headless`) | the valley as a game `meng.runtime` steps, seeks and branches; a hand over it (torch, pour, push, rain, lightning, a rod, the wind) is how it is poked |
| [headless/src/sim](headless/src/sim) | the valley as carriers of matter: bodies, air and poured water in one step, the verbs kept as causes, `observe` and `explain` |

```sh
mcpp test -p showcase.glade.headless   # the same bits twice and on a branch; three of the four goals met, each answer explained
```

There is no picture, sound or window.

## Agent surface

The valley is the subject: what an agent reads is each thing's material, warmth, wetness and whether it burns, and the goals; it acts by the verbs, tries them on a branch, and reads why from the causes.

## Experimental

- **Target**: emergence of the class of an open-world sandbox (side by side with a comparable scene of Breath of the Wild, T5.8f): fire, water, wind, ice and lightning answering by the laws, every answer explainable.
- **Now**: the simulation (T5.8a) — terrain, carriers in one state that is a value, the seven verbs as causes; the game at the runtime (T5.8b): an agent reading only the view meets three of the four goals by trying the hand on branches (3 branches), each answer back to the hand (`glade.headless`).
- **Gap**: magnitudes are not yet physical — a struck 56 kg iron rod cools in about 1 s where m·c/(h·A) is about 35 min, a 115 kg block of ice melts in 1.6 s by a campfire (R11: capacity by mass alone, every pair's weight 1, no radiation); burning has no energy balance; an answer that came through the air stops there (the air's own record is not linked into the chain); no picture, sound or window yet (T5.8c–e); the storm goal is not met (a struck rod's heat is R11's).
- **Limits**: one valley; CPU only.
- **Graduation to preview**: T5.8c–e done; the storm goal met; R11's magnitudes within a stated tolerance of hand calculation; one headless check on every tier-1 row.
