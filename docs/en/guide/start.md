# Start

Ten minutes: the tools, an application, running it, an agent pressing its button.

## 1. Tools

Building is [mcpp](https://github.com/mcpp-community/mcpp)'s, installed through xlings; the compiler and the rest are pinned by the project and fetched at the first build.

```sh
xlings install mcpp
```

The `omui` command is built from the repository for now (there is no release yet):

```sh
git clone https://github.com/meng-engine/omui && cd omui
mcpp build -p omui.cli        # gives omui: put it on your PATH
omui doctor                   # which tools are missing, and what each is for
```

## 2. A project, running

```sh
omui new hello                # the TypeScript template; --template app-cpp for C++, app-terminal for a terminal; `omui templates` for all
cd hello
omui dev                      # development mode: a save shows at once; with Meng Studio, the window is its own designer
```

`app/main.ts` is the whole application (as [Meng Studio's Live Design example](../../../modules/projects/mstudio/examples/live-design) starts):

<!-- code: mstudio:examples/live-design/design/start.ts#counter -->
```ts
import { signal, fmt, column, text, button, mount } from "openmui";

const clicks = signal(0);

export const App = () =>
  column({ padding: 24, gap: 12 }, [
    // The page's heading too (role and level): its document's h1 on the Web, a reader's first heading.
    text({ text: "Hello from subscription", style: "title", role: "heading", level: 1 }),
    text({ id: "count", text: fmt("Clicked {} times", clicks), style: "heading" }),
    button({ id: "click", text: "Click me", variant: "primary", onActivated: () => clicks.update((n: number) => n + 1) }),
  ]);

mount("main", App());
```

Change the file while the window is open and save: the interface changes, and the count stays.

## 3. The everyday commands

| Command | What it does |
|---|---|
| `omui dev` | runs in development mode (`--headless` for no window) |
| `omui run [--release]` | runs as it ships |
| `omui test` | runs the tests |
| `omui build [--release]` | builds |

mcpp is underneath; `mcpp run` and `mcpp test` give the same results.

## 4. An agent presses the button

With the application running, in another terminal:

```sh
omui agent ls                                  # the applications that can be operated
omui agent snapshot hello --interactive        # what can be operated in it now
omui agent act hello main/click activate       # press that button
```

The count in the window went up by one. The agent used the button you use, not a coordinate.

## 5. As it ships: data on a shared runtime

A TypeScript application is data: its `mcpp.toml`, `omui.config.ts` and `app/`, a few kilobytes. Its manifest says what it needs of a runtime in `[package.metadata.openmui.runtime]`: `openmui = "0.5"`, the specification its scripts are written against; `needs = ["agent"]`, the capabilities it uses (`agent`, `generate`, `gpu`, `accessibility-bridge`); and, only if it must, one runtime exactly, `runtime = "=0.1.0"`. The template writes the first.

`omui-launch` reads no TOML: it reads `mcpp.toml.json`, the manifest as JSON beside `mcpp.toml`, which `omui run` and `omui package` write. An application shipped as data carries it. After a change of `mcpp.toml`, run one of the two before starting `omui-launch` by hand, so that it reads the new declaration. `omui package` packs the application beside its program (the template's `[pack] include`: `mcpp.toml`, the snapshot, `omui.config.ts`, `app/`), and the packaged program runs that application wherever it is started.

Runtimes of several versions are installed side by side, each in a directory of its own. `omui-launch`, which the runtime's package puts on the PATH, starts the application on the newest installed one that satisfies what it declares; `omui run` goes through it when one does.

```sh
omui-launch --which .         # the runtime it would start on (runtime@1), or why none does
omui-launch . -- --headless   # started on it; what follows -- goes to the player
omui doctor                   # the section held to what the launcher reads, and the runtime it takes
```

When no installed runtime satisfies it, `omui-launch` says why each one does not and the command that installs one (`xlings install omui-runtime@0.1`), and exits with 2.

The shared runtime needs xlings on the machine: it serves developers, tools and several omui applications on one machine. An application for people at large, an app store or the Web carries its own runtime (`omui package`, `omui build --web`). There is no release yet, so no runtime is published.

## When something goes wrong

- **A tool is missing**: `omui doctor` names each missing tool and what it is for; `omui tools install` installs the ones the project names (through xlings).
- **The first build is slow**: the compiler and the libraries pinned by the project are fetched and built once; the builds after it are incremental.
- **`omui agent ls` does not list the application**: an application is listed while it runs, by a descriptor in the per-user runtime directory (`$XDG_RUNTIME_DIR/openmui`, else a temporary one). One left behind by a crashed run is listed too; connecting tells which are alive.
- **More detail**: `OMUI_LOG` (or `--log`) sets the log levels by category, for example `OMUI_LOG=agent=debug`.

## Next

- [Interfaces](ui.md): state, layout, components, themes.
- [Agents](agent.md): connecting Claude Code and others to your application.
