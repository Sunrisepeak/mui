# Design

## The problem

An application needs services the operating system gives: telling the person something outside its window, letting the person choose a file, learning how the person prefers things to look and move. Each system offers them through a different interface, some as protocols and some as objects, and most answer asynchronously. A framework that calls them directly carries platform code in every layer above it.

## The model

```
application, or a framework's desktop host
        |  one contract a service: notify, pick, preferences
      mpal            a backend chosen by platform question
        |
   mcpplibs.os        primitives: local connections, processes, the environment, object models
        |
  openkal, or the system itself
```

`mcpplibs.os` holds the system's primitives. mpal holds the system's services. Nothing in mpal draws: a drawn stand-in for a service, and the choice between native and drawn, belong to the interface layer above (omui's `Runtime::NativeSurfaces`).

## Core contracts

| Contract | Where | What it fixes |
|---|---|---|
| `Error` | [src/error.cppm](../src/error.cppm) | four codes: `unsupported`, `unavailable`, `refused`, `failed`, with a text |
| `notify`, `Notifier` | [src/notify.cppm](../src/notify.cppm) | a notification shown, its actions, the person's answer |
| `pick` | [src/pick.cppm](../src/pick.cppm) | files or folders the person chooses; empty when cancelled |
| `preferences`, `PreferenceWatch` | [src/preferences.cppm](../src/preferences.cppm) | appearance and motion, read and watched |
| `dbus::Bus` | [src/dbus/dbus.cppm](../src/dbus/dbus.cppm) | marshalling, authentication, calls and signals |
| the native centre | [src/native.cppm](../src/native.cppm) | the same notification contract over Windows's and macOS's object models |

Details of each: [services.md](services.md).

## Decisions

| Decision | Reason | Not taken |
|---|---|---|
| A service is not a primitive. What the kernel or the C library answers belongs to `mcpplibs.os`; a conversation with a session or system service, with an effect the person sees, belongs here | the two change for different reasons, and a command-line tool needs the first only | services inside `mcpplibs.os` |
| One contract a service, named by its purpose; a platform without it answers `unsupported` | a caller can tell that nothing happened and draw its own | an interface per platform; a call that silently does nothing |
| One build for every system: a native build decides with `os::can_run_on`, an openkal image asks `os::host()` | an image runs on several systems, so the choice has a run-time half | a package or a feature per platform |
| mpal speaks D-Bus itself (`:dbus`) | no system library or header, and the same code works from an image | libdbus (its licence), sd-bus (a system library) |
| Object-model services go through `mcpplibs.os`'s COM and Objective-C models, in units built for that system alone | no SDK header enters the sources | platform headers in the contract's units |
| No threads of mpal's own: answers are pulled with `next(wait)`, and `stop()` ends a wait from another thread | the caller decides where waiting happens | callbacks on a thread mpal starts |

## Bounds

- Layer 0. Dependencies: `mcpplibs.os`, and `mlibs.utils` for the Windows backend's quoting.
- Input (keys, pointers, touch, gamepads, the input method) is not a service: it arrives with the window, from the interface's host.
- A primitive that mpal needs and `mcpplibs.os` lacks is added there, not here.
- A service that takes pixels and returns events, such as a surface, sits above the renderer and not in this package.
- An openkal image reaches services spoken as protocols. It answers `unsupported` for object-model services.
- A sandboxed or headless system without a session service answers `unavailable`.
