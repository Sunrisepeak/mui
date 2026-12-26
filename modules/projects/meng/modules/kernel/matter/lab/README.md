# meng.matter.lab

The material lab: matter designed live by people and agents, headless. A definition, its look and a scene are files; the world is played again whenever one changes, with history, branches and claims (the `matter-lab` command). Detail: [matter-lab](../../../../docs/matter-lab.md).

![A hearth of wood and a pile of coal beside it, both alight](media/coal-beside-wood.png)

Wood (left) lit at 900 K; coal (right), a material added as one row, caught at 1100 K and burns slower. `matter-lab picture` plays [the scene](media/coal-beside-wood.jsonl) again from its directory to the same bytes.

```sh
matter-lab new lab --shape 64x32
matter-lab run lab --actor agent:claude      # requests a line each, answered in records
matter-lab serve lab                         # an endpoint several agents connect to
matter-lab picture lab --out again.png --steps 400
```

| Source | Holds |
|---|---|
| `materials/<name>.json`, `laws.json`, `look.json` | One row a material, the laws, the appearance |
| `scene.json` | What was placed and applied, when and by whom |
| `.lab/` | The history |

## Edges

A change with a problem replaces nothing and says where in the sources' own terms. Time is the field's. TypeScript is not evaluated: give the snapshot. A person's window is this subject under an interface.

## Agent surface

Subject `lab` (`meng.matter.lab@0.1`) beside `field`, `matter` and `frame`; a source is its path. Observation: `lab.describe`, `read`, `diff`. Operations: `lab.material`, `law`, `edit`, `reset`, each kept as a commit, `lab.try` as the preview. Causes: `lab.explain` and `matter.explain`. History (`commit`, `branch`, `merge`, `revert`, `tag`) and claims are enforced where a change is decided, after openas. Catalog: [lab.ops.xdef.ts](lab.ops.xdef.ts), order of use [lab.ops.md](src/lab.ops.md).

Tests: `tests/lab_test.cpp`: the agent contract's suite on the lab; the recorded script draws the picture above byte for byte.
