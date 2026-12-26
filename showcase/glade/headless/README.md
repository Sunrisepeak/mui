# showcase.glade.headless

Glade on its own: a valley of matter that `meng.runtime` steps, seeks and branches, with a hand over it that a person or an agent holds.

```cpp
import showcase.glade.headless;

glade::Standalone game(glade::begin());
meng::agent::SubjectSession session({&game});   // world.observe, world.act, world.step, world.branch
```

- The hand: the pointer aims over the valley (x −10 to 12 m, z −4 to 4 m); buttons torch, pour, push, rain, lightning and a rod; axes push and wind.
- The view is the semantic projection with the goals; shown everything, it adds why each changed thing is what it became.
- The simulation is [src/sim](src/sim), with its materials as a pack of properties in [glade.matter.xdef.ts](glade.matter.xdef.ts).
- There is no picture or sound, and the valley is CPU only.

`mcpp test -p showcase.glade.headless` holds the same bits twice and on a branch, meets three goals from the view alone with the chain of causes, and runs the valley at the runtime.

## Agent surface

The subject is the runtime's `world`: the view and each thing's causes as observation, the verbs as operations with their effects kept as causes, a branch as the preview. See [Glade](../README.md) for the label and the gaps.
