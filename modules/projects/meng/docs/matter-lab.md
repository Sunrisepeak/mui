# The material lab

`meng.matter.lab` is where matter is designed: a definition of [matter](matter.md), its look and a scene to try them in, the world played again whenever one of them changes, by people and agents, with history, branches and claims and no window. What happens when two things meet is nobody's rule, so designing matter is changing a number and watching a world. The sources are the single truth; an edit is live at once; every step is a commit; several actors work without stepping on each other. History and claims are the agent kernel's.

## A lab is a directory

| Source | Holds |
|---|---|
| `materials/<name>.json` | A material's row: properties, tags, and `look` (colour and grain) when the pack colours it itself. One file a material, so two added on two branches merge |
| `laws.json` | The laws, in order, one a line |
| `look.json` | The appearance without its materials: phases and states |
| `scene.json` | Shape, fill and the edits: what was placed and applied, at which step and by whom |
| `channels.json`, `columns.json` | When the definition adds its own |

Sources are JSON kept one row a line, so history can report and merge by line. Beside them the lab writes the snapshots a world ships (`world.matter.xdef.json`, `world.appearance.xdef.json`) and keeps its history under `.lab/`. A change prepares the definition again, checks the look and plays the scene again, edit by edit, before anything is replaced; one with a problem changes nothing and says where in the sources' own terms (`materials/ghost.json /burnt`). The answer to a change is what it did to the world. How far the scene is played is not a source: `field.step` moves it and `field.seek` back drops the edits made after.

## A session

`matter-lab new lab --shape 64x32`, then requests a line each (`matter-lab run lab --actor agent:claude`). The whole script of a hearth with a pile of coal beside it is [media/coal-beside-wood.jsonl](../modules/kernel/matter/lab/media/coal-beside-wood.jsonl).

```jsonl
{"op":"matter.place","material":"wood","region":[4,27,22,2]}
{"op":"matter.apply","channel":"temperature","set":900,"region":[4,27,2,1]}
{"op":"lab.commit","message":"a hearth of wood, a wall beside it"}
{"op":"lab.material","name":"coal","properties":{"density":1400,"thermal":1,"ignition":700,"fuel":900,"heat":120,"burnt":"ash"},"intent":"coal: harder to light than wood, burns longer and hotter"}
{"op":"matter.explain","cell":[36,27],"law":"burns"}
{"op":"lab.try","material":"coal","properties":{"ignition":560}}
{"op":"lab.picture","scale":8}
```

A new material is a row: no law is added, `burns` reads `ignition`, `fuel` and the oxygen beside a thing whatever the thing is. `matter.explain` says why a cell did not catch (`temperature >= ignition` fails, with the values read). `lab.try` plays the same scene under a change without changing anything. `lab.explain` says who wrote a row's line and why. `matter-lab picture` plays the scene from its directory to the same bytes.

![Wood and coal alight in the lab](../modules/kernel/matter/lab/media/coal-beside-wood.png)

## Several at one lab

`matter-lab serve lab` is an endpoint agents connect to, each session with its own identity. `lab.claim` leases a part (`materials/<name>`, `laws/<name>`, `look`, `scene`, or a subtree); another's change waits and is told who holds it and why; reading never waits and a person is never held. `lab.branch`, `lab.switch` and `lab.merge` work by source and by line: two properties of one material are both set; the same line changed on both merges nothing and names the sources. The merged definition is prepared and played before it is kept.

## The command

```sh
matter-lab new DIR [--matter FILE] [--look FILE] [--shape WxH] [--filled NAME]
matter-lab run DIR [--script FILE] [--actor ACTOR]    # requests a line each, answered in records
matter-lab serve DIR [--name NAME]                    # an endpoint agents connect to
matter-lab picture DIR --out PNG [--steps N] [--scale N]
```

Exit 0 done, 1 failed with the reason, 2 a wrong command. A definition written in TypeScript is given as its snapshot (`xdef snapshot`). In a program: `meng::matter::lab::Lab::create` or `Lab::open`, then a `meng::agent::SubjectSession` over `lab->subjects()`.

## Agent surface

The lab is a subject of the agent kernel and its history's sources; every operation is decided first (openas). Catalog: [lab.ops.xdef.ts](../modules/kernel/matter/lab/lab.ops.xdef.ts); order of use: [lab.ops.md](../modules/kernel/matter/lab/src/lab.ops.md).

| Aspect | Operations and meaning |
|---|---|
| Subject and addresses | `lab` (`meng.matter.lab@0.1`), beside `field`, `matter` and `frame` in one session. A source is its path; a part is the path without `.json` |
| State | The sources' texts and the field they made; the hash covers both |
| Observation | `lab.describe`, `lab.read`, `lab.diff` |
| Control | `lab.material`, `lab.law`, `lab.edit`, `lab.reset`: one source changed, all or nothing, kept as a commit |
| Preview | `lab.try` |
| Causes and source | `lab.explain`; from a pixel to a row by `frame.at`, then `matter.explain`, then `lab.explain` |
| History and authority | `lab.history`, `commit`, `branch`, `switch`, `revert`, `merge`, `tag`; `lab.claim`, `release`, `claims`; a session's actor is the session's, never what a request says |
| As a design | `meng.agent.design@1`: materials, laws and channels as trees of typed properties, each written by a `lab.*` request |
| Not here | Time is the field's; bodies are dynamics'; TypeScript is not evaluated; a person's window is this subject under an interface |

Checked by [tests/lab_test.cpp](../modules/kernel/matter/lab/tests/lab_test.cpp): the agent contract's suite (time reported unsupported), a new material that lights and burns by the standard laws, a row changed and reverted, sources with problems refused, two agents and a person under claims, a merge, the scene replayed from disk to the same hash.
