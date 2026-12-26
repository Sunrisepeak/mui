# Glade sim

The simulation of [Glade](../../..): a pocket valley of matter (ground, a stream with a footbridge, grass, a campfire, a crate, a block of ice, trees) poked by a few verbs and answering by the laws.

```cpp
import showcase.glade.sim;

auto state = glade::start(glade::level::glade());
glade::torch(state, {-3, 0.15f, 0}, 1);   // a torch held to the near bank's grass for a second
glade::run(state, 1200);                  // twenty seconds
glade::explain(state, "crate");           // why it burns: back through the grass and the footbridge to the torch
```

- **One step for every carrier.** Bodies are `meng.dynamics`' rigid3 world and instances of matter; the air is a field (`meng.field`); poured water is particles (`meng.particles`). Nothing here says what fire, water or wind do: the standard laws do, with [Glade's materials](../../glade.matter.xdef.ts).
- **Verbs** are `torch`, `pour`, `drop`, `push`, `wind`, `rain` and `strike`, each a quantity applied from outside and kept as a cause.
- **Seen and said.** `observe` is each thing's material, warmth, whether it burns, how wet and whether it is open to the sky; `explain` is the chain of causes in words.
- **A value.** A state copied is a branch; `checksum` hashes every carrier.
- **Tasks.** `across`, `campfire`, `ice` and `storm`; `storm` (the campfire lit by lightning on a rod) is not met.
