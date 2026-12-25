# mlibs.devtools

The checks every repository of the system runs on itself, as a library and its program `mlibs-devtools`. Label: **stable**.

```sh
mcpp run mlibs-devtools -p tools/devtools -- lint
mcpp run mlibs-devtools -p tools/devtools -- govern -- mcpp test --workspace
mlibs-devtools ci plan --lanes "all -android"
```

| Command | What |
|---|---|
| `lint` | the repository's rules; `--self-test` shows each catches its violation |
| `govern` | a command held within 90% of the machine |
| `ci` | plan and request CI's lanes; read a run against the red list |
| `api`, `docs`, `closure` | exported surfaces and generated pages, checked for currency |
| `lead`, `gpu`, `consumer` | the comparison ledger; a device for tests; out-of-tree probes |

A repository's own tool is this library with its own checks. Exit codes say whether a rule is broken or a failure is new; `ci --json` is structured.

Details: [the repository tool](../../modules/mlibs/docs/devtools.md). Test: `mcpp test -p mlibs.devtools`.
