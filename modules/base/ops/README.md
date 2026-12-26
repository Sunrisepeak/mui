# mlibs.ops

An operation catalog (`<product>.ops.xdef.ts`, kind `ops`) to its C++ table, its tools' listing and its reference. Label: **stable**.

```sh
ops-gen acme.ops.xdef.ts            # write the outputs beside the catalog
ops-gen acme.ops.xdef.ts --check    # exit 1 when an output is stale
```

| Output | What |
|---|---|
| `<module>:catalog` (C++) | `meng::agent::control::CatalogEntry` rows: name, openas effect, parameters, result, cost, undo, cancellation |
| `<product>.ops.json` | the operations as tools, each with a JSON schema of its parameters |
| `<product>.ops.md` | the reference a person reads |
| `--js` | a page's interface, `<product>.ops.js` and `.ops.d.ts` |

- A catalog also carries tiers of agent players, tasks (requests in order) and rules (with a request refused and one taken).
- Every problem is reported with its line before anything is written.
- A catalog is evaluated with `defineOps` alone: it reads the same in a workspace, in a project and in a person's directory.
- The kernel that serves catalogs is [magent](https://github.com/meng-engine/magent)'s; a project below omui makes its catalog without omui.

See [declared data](../../mlibs/docs/data.md). Test: `mcpp test -p mlibs.ops`.
