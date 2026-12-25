# AGENTS.md — mpal

The rules of the whole system (layers, single owners, agent-native design, determinism, code style, tests, records) are the system's `AGENTS.md`, published in [meng-engine/.github](https://github.com/meng-engine/.github); they hold here in full. This file adds what holds in this repository only.

## What this repository is

- One package, `mcpplibs.mpal` (D-293), at the repository's root: the services an operating system gives an application, above `mcpplibs.os` (openkal → os → mpal), layer 0. It depends on `mcpplibs.os`, and on `mlibs.utils` for quoting; its tool sits on mlibs.devtools.

## Rules of this repository

- **A service, never a primitive**: a call the kernel or the C library answers belongs to `mcpplibs.os` (ask there); a conversation with a session's or a system's service, with an effect the person sees, belongs here. Drawing is neither's: mpal takes pixels and gives back events.
- **One contract a service, by what it is for**; a platform that does not give it answers `unsupported`, never pretends.
- **One build for every system**: a backend is chosen by `mcpplibs.os`'s platform questions (`if constexpr` for a native build, `os::host()` for an openkal image); object-model services (Windows, macOS) go through `mcpplibs.os`'s object models in that system's own unit. No system header anywhere; no libdbus, no sd-bus.
- **No threads of its own**: answers are pulled (`next(wait)`); a program that must not wait listens on a second connection in its own thread.
- **Tests talk to fakes of the services** (a bus and a portal of the test's own) and, where CI has it, to the real one (a `dbus-daemon`).

## Checks

Run through the governor (90% of the machine at most): `mpal-devtools govern -- mcpp …`.

| What | Command |
|---|---|
| The repositories below, beside it (after a clone, and when its manifests take new commits) | `mcpp run mpal-devtools -p tools/devtools -- lower` |
| Lint (last line `lint: 0 problem(s)`) | `mcpp run mpal-devtools -p tools/devtools -- lint`; `lint --self-test` |
| The suite | `mpal-devtools govern -- mcpp test -p mcpplibs.mpal`; as an image: `--target x86_64-openkal` |
| The surface | `mpal-devtools api -p . --check` (`api.omui.txt`) |
| CI | `mpal-devtools ci plan` (lanes in `.github/ci.lanes.xdef.json`; the macOS and Windows rows show a notification for real) |

## Records

- [STATUS.md](STATUS.md): this repository's open tasks and reds, at most 200 lines, a row a task (≤ 600 characters, with its evidence).
- A commit is one checkpoint with its evidence in the body; its subject at most 100 characters. Work arrives on the `design` branch's pull request; it merges with a merge commit only at release quality.
- Detail lives in [docs/](docs); each README stays within 50 lines.
