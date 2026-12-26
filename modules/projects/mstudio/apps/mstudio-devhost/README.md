# mstudio.devhost

`omui dev` for an application written in C++: the host owns the window, and builds come and go inside it.

```sh
mstudio-devhost --project DIR
```

- The application is built in the background as its sources change and runs in a process of its own, drawn in the host's window.
- A new build takes over with what the person set, faded in. A build that fails shows its problems over the one that runs.
- The design's history is the host's, so it outlives each build.

The application is the subject, at its own agent endpoint. `omui dev` finds this program when Meng Studio is among the project's dependencies ([docs/contributions.md](../../docs/contributions.md)). Label: stable, over a preview part, the designer's history verbs.
