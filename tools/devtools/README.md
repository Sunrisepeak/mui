# mlibs.devtools

The repositories' common tool: the checks every repository of the system runs on itself, as a library and its program `mlibs-devtools`. A repository's own tool adds its checks to these.

| Command | What it does |
|---|---|
| `lint` | The rules: sources, layers, ownership, layout, READMEs, manifests, links (`--list` names them, `--self-test`) |
| `api` | A package's exported surface as text, committed as `api.omui.txt` |
| `ci` | A run read row by row; which lanes a run tests and what they cost (`plan`, `request`) |
| `govern` | A build or test held within a share of the machine's processors and memory |
| `incremental` | The same build twice: the second must touch nothing |
| `check` | Sizes, budgets and the other verdicts that need a build |
| `docs`, `lead` | Pages generated from labels and from the ledger of comparisons |
| `gpu` | A device for the device tests: software as CI's, or `--real` |
| `consumer` | A project outside the repository, made and built as a user's is |

```sh
mcpp run mlibs-devtools -p mlibs.devtools -- lint
mcpp run mlibs-devtools -p mlibs.devtools -- govern -- mcpp test --workspace
mcpp run mlibs-devtools -p mlibs.devtools -- api -p src --write
```

- A rule's data (layers, owners, allowed exceptions) are declared files beside the repository's sources; the tool holds none of a project's names.
- `govern` takes 90 % of the machine by default and runs what it starts at a low priority; two builds at once share it by `--jobs`.
- An exit code of 0 is a pass; what could not be run is said and is no pass.

Each command in full: [docs/commands.md](docs/commands.md).
